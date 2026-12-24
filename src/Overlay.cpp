#include "Overlay.h"

#include "Manager.h"

#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#	define NOMINMAX
#endif
#include <windows.h>

#include <MinHook.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <intrin.h>
#include <psapi.h>
#undef ERROR

#include "SKSEMenuFramework.h"

#include <utility>

namespace DIUI::Overlay
{
	namespace
	{
		constexpr float       kShown = 0.996f;
		constexpr float       kHidden = 0.004f;
		constexpr std::size_t kMaxWindows = 24;
		constexpr int         kSettled = 90;  // frames in one place before a window gets its own entry
		constexpr float       kStillThere = 2.0f;

		struct Window
		{
			Core::Region region;
			int          frames{ 0 };
			bool         listed{ false };
			float        opacity{ 1.0f };
			float        age{ 0.0f };
			Element*     element{ nullptr };
		};

		// One mod that draws its own widgets.
		struct Source
		{
			std::string         name;  // DLL name without extension
			std::vector<Window> windows;
			float               opacity{ 1.0f };
			float               age{ 0.0f };
			std::uint64_t       drawn{ 0 };  // indices this frame, as a cheap sign that the content changed
			std::uint64_t       before{ 0 };
			Element*            element{ nullptr };

			// draw list being drawn now
			int  baseVertex{ -1 };
			UINT lastStart{ 0 };
			int  window{ -1 };
		};

		std::mutex                           mutex;  // taken after the manager's, never before it
		std::vector<std::unique_ptr<Source>> sources;

		struct Module
		{
			std::uintptr_t begin;
			std::uintptr_t end;
			Source*        source;  // null: not a widget mod
		};
		std::vector<Module> modules;  // asking Windows on every draw call would be slow
		std::atomic<bool>                    gameplay{ false };
		std::atomic<std::uint64_t>           lastSync{ 0 };

		// The HUD stops ticking while the game is paused, so a stale answer means "not in gameplay".
		bool Filtering() { return gameplay.load(std::memory_order_relaxed) && GetTickCount64() - lastSync.load(std::memory_order_relaxed) < 250; }

		// Address ranges already judged, so the game's own draw calls cost one comparison.
		std::uintptr_t gameBegin{ 0 };
		std::uintptr_t gameEnd{ 0 };

		std::unique_ptr<Source> MakeSource(std::string a_name)
		{
			auto source = std::make_unique<Source>();
			source->name = std::move(a_name);
			return source;
		}

		std::string ModuleName(HMODULE a_module, bool& a_plugin)
		{
			char       path[MAX_PATH]{};
			const auto length = GetModuleFileNameA(a_module, path, MAX_PATH);
			const auto text = std::string_view{ path, length };
			a_plugin = Core::Glob("*\\SKSE\\Plugins\\*", text);
			return Core::FileStem(text);
		}

		Source* SourceOf(void* a_caller)
		{
			const auto address = reinterpret_cast<std::uintptr_t>(a_caller);
			for (const auto& known : modules) {
				if (address >= known.begin && address < known.end) {
					return known.source;
				}
			}
			HMODULE    module = nullptr;
			MODULEINFO info{};
			if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, static_cast<const char*>(a_caller), &module) ||
				!GetModuleInformation(GetCurrentProcess(), module, &info, sizeof(info))) {
				return nullptr;
			}
			bool       plugin = false;
			auto       name = ModuleName(module, plugin);
			Source*    source = nullptr;
			if (plugin && !Core::IsOffLimitsOverlay(name)) {
				sources.push_back(MakeSource(std::move(name)));
				source = sources.back().get();
			}
			const auto begin = reinterpret_cast<std::uintptr_t>(info.lpBaseOfDll);
			modules.push_back({ begin, begin + info.SizeOfImage, source });
			return source;
		}

		// Private ImGui: caught at the draw call

		using DrawIndexed_t = void(STDMETHODCALLTYPE*)(ID3D11DeviceContext*, UINT, UINT, INT);
		DrawIndexed_t       drawIndexed{ nullptr };
		ID3D11PixelShader*  fadeShader{ nullptr };
		ID3D11Buffer*       fadeBuffer{ nullptr };

		// ImGui's own pixel shader, with one extra multiply.
		constexpr std::string_view kFadeShader = R"(
cbuffer Fade : register(b0) { float4 fade; };
struct PS_INPUT { float4 pos : SV_POSITION; float4 col : COLOR0; float2 uv : TEXCOORD0; };
sampler sampler0;
Texture2D texture0;
float4 main(PS_INPUT input) : SV_Target { float4 c = input.col * texture0.Sample(sampler0, input.uv); c.a *= fade.x; return c; }
)";

		void MakeFade(ID3D11DeviceContext* a_context)
		{
			static bool tried = false;
			if (std::exchange(tried, true)) {
				return;
			}
			ID3D11Device* device = nullptr;
			a_context->GetDevice(&device);
			if (!device) {
				return;
			}
			ID3DBlob* code = nullptr;
			if (SUCCEEDED(D3DCompile(kFadeShader.data(), kFadeShader.size(), nullptr, nullptr, nullptr, "main", "ps_4_0", 0, 0, &code, nullptr))) {
				D3D11_BUFFER_DESC desc{};
				desc.ByteWidth = 16;
				desc.Usage = D3D11_USAGE_DYNAMIC;
				desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
				desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
				if (FAILED(device->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &fadeShader)) ||
					FAILED(device->CreateBuffer(&desc, nullptr, &fadeBuffer))) {
					fadeShader = nullptr;
				}
				code->Release();
			}
			device->Release();
			if (!fadeShader) {
				REX::WARN("No fade shader. Overlay widgets will switch instead of fading");
			}
		}

		// ImGui vertices are 20 bytes with 16-bit indices. Anything else in a plugin is its own rendering.
		bool IsImGui(ID3D11DeviceContext* a_context)
		{
			ID3D11Buffer* buffer = nullptr;
			UINT          stride = 0;
			UINT          offset = 0;
			a_context->IAGetVertexBuffers(0, 1, &buffer, &stride, &offset);
			if (buffer) {
				buffer->Release();
			}
			DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
			a_context->IAGetIndexBuffer(&buffer, &format, &offset);
			if (buffer) {
				buffer->Release();
			}
			return stride == 20 && format == DXGI_FORMAT_R16_UINT;
		}

		Core::Region ClipRegion(ID3D11DeviceContext* a_context)
		{
			UINT           count = 1;
			D3D11_VIEWPORT view{};
			a_context->RSGetViewports(&count, &view);
			D3D11_RECT rect{};
			count = 1;
			a_context->RSGetScissorRects(&count, &rect);
			if (count == 0 || view.Width < 1.0f || view.Height < 1.0f) {
				return {};
			}
			const auto percent = [](LONG a_value, float a_size) { return static_cast<int>(std::lround(100.0f * static_cast<float>(a_value) / a_size)); };
			return { percent(rect.left, view.Width), percent(rect.top, view.Height), percent(rect.right, view.Width), percent(rect.bottom, view.Height) };
		}

		// Each ImGui window is one draw list, and each list starts with a new base vertex.
		int WindowAt(Source& a_source, const Core::Region& a_region)
		{
			if (a_region.Empty() || a_region.FullScreen()) {
				return -1;
			}
			for (std::size_t i = 0; i < a_source.windows.size(); ++i) {
				auto& window = a_source.windows[i];
				if (window.region.Near(a_region)) {
					++window.frames;
					window.age = 0.0f;
					return static_cast<int>(i);
				}
			}
			if (a_source.windows.size() >= kMaxWindows) {
				// Windows that follow something around never settle; reuse their places.
				const auto it = std::ranges::find_if(a_source.windows, [](const Window& a_window) { return !a_window.listed && a_window.age > 0.0f; });
				if (it == a_source.windows.end()) {
					return -1;
				}
				*it = Window{ .region = a_region };
				return static_cast<int>(it - a_source.windows.begin());
			}
			a_source.windows.push_back({ .region = a_region });
			return static_cast<int>(a_source.windows.size()) - 1;
		}

		void STDMETHODCALLTYPE DrawIndexedHook(ID3D11DeviceContext* a_context, UINT a_count, UINT a_start, INT a_base)
		{
			const auto caller = _ReturnAddress();
			const auto address = reinterpret_cast<std::uintptr_t>(caller);
			if (address >= gameBegin && address < gameEnd) {
				return drawIndexed(a_context, a_count, a_start, a_base);
			}

			float opacity = 1.0f;
			{
				const std::scoped_lock lock{ mutex };
				const auto             source = SourceOf(caller);
				if (source && IsImGui(a_context)) {
					source->age = 0.0f;
					source->drawn += a_count;
					if (a_base != source->baseVertex || a_start < source->lastStart) {
						source->baseVertex = a_base;
						source->window = WindowAt(*source, ClipRegion(a_context));
					}
					source->lastStart = a_start;
					opacity = source->opacity;
					if (source->window >= 0) {
						opacity *= source->windows[static_cast<std::size_t>(source->window)].opacity;
					}
				}
			}
			// Settings pages and character sheets live in the same DLLs. Outside gameplay everything is left alone.
			if (opacity >= kShown || !Filtering()) {
				return drawIndexed(a_context, a_count, a_start, a_base);
			}
			if (opacity <= kHidden) {
				return;
			}

			MakeFade(a_context);
			D3D11_MAPPED_SUBRESOURCE map{};
			if (!fadeShader || FAILED(a_context->Map(fadeBuffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &map))) {
				if (opacity >= 0.5f) {
					drawIndexed(a_context, a_count, a_start, a_base);
				}
				return;
			}
			const float value[4]{ opacity, 0.0f, 0.0f, 0.0f };
			std::memcpy(map.pData, value, sizeof(value));
			a_context->Unmap(fadeBuffer, 0);

			ID3D11PixelShader* oldShader = nullptr;
			ID3D11Buffer*      oldBuffer = nullptr;
			a_context->PSGetShader(&oldShader, nullptr, nullptr);
			a_context->PSGetConstantBuffers(0, 1, &oldBuffer);
			a_context->PSSetShader(fadeShader, nullptr, 0);
			a_context->PSSetConstantBuffers(0, 1, &fadeBuffer);
			drawIndexed(a_context, a_count, a_start, a_base);
			a_context->PSSetShader(oldShader, nullptr, 0);
			a_context->PSSetConstantBuffers(0, 1, &oldBuffer);
			if (oldShader) {
				oldShader->Release();
			}
			if (oldBuffer) {
				oldBuffer->Release();
			}
		}

		// Shared ImGui: SKSE Menu Framework calls each mod's HUD callback itself.
		// The callbacks take no arguments, so every registration gets its own numbered stand-in.

		using Callback = void(__stdcall*)();
		using Register_t = std::int64_t (*)(Callback);

		constexpr std::size_t           kSlots = 64;
		std::array<Callback, kSlots>    callbacks{};
		std::array<Source*, kSlots>     callbackSources{};
		std::size_t                     used{ 0 };
		Register_t                      registerHud{ nullptr };

		int VertexCount(ImGuiMCP::ImDrawList* a_list) { return a_list ? a_list->VtxBuffer.Size : 0; }

		void FadeVertices(ImGuiMCP::ImDrawList* a_list, int a_from, float a_opacity)
		{
			for (int i = a_from; a_list && i < a_list->VtxBuffer.Size; ++i) {
				auto&      color = a_list->VtxBuffer.Data[i].col;
				const auto alpha = static_cast<std::uint32_t>(static_cast<float>(color >> 24) * a_opacity);
				color = (color & 0x00FFFFFFu) | (alpha << 24);
			}
		}

		void RunSlot(std::size_t a_slot)
		{
			float opacity = 1.0f;
			{
				const std::scoped_lock lock{ mutex };
				auto&                  source = *callbackSources[a_slot];
				source.age = 0.0f;
				opacity = Filtering() ? source.opacity : 1.0f;
			}
			if (opacity <= kHidden) {
				return;
			}
			if (opacity >= kShown) {
				callbacks[a_slot]();
				return;
			}
			const auto back = ImGuiMCP::GetBackgroundDrawList();
			const auto front = ImGuiMCP::GetForegroundDrawList();
			const int  backFrom = VertexCount(back);
			const int  frontFrom = VertexCount(front);
			ImGuiMCP::PushStyleVar(ImGuiMCP::ImGuiStyleVar_Alpha, opacity);
			callbacks[a_slot]();
			ImGuiMCP::PopStyleVar();
			FadeVertices(back, backFrom, opacity);
			FadeVertices(front, frontFrom, opacity);
		}

		template <std::size_t I>
		void __stdcall Slot()
		{
			RunSlot(I);
		}

		constexpr auto slots = []<std::size_t... I>(std::index_sequence<I...>) {
			return std::array<Callback, sizeof...(I)>{ &Slot<I>... };
		}(std::make_index_sequence<kSlots>{});

		std::int64_t RegisterHudHook(Callback a_callback)
		{
			{
				const std::scoped_lock lock{ mutex };
				const auto             source = SourceOf(reinterpret_cast<void*>(a_callback));
				if (source && used < kSlots) {
					callbacks[used] = a_callback;
					callbackSources[used] = source;
					a_callback = slots[used++];
				}
			}
			return registerHud(a_callback);
		}

		bool InGameplay()
		{
			const auto ui = RE::UI::GetSingleton();
			if (!ui || ui->GameIsPaused() || SKSEMenuFramework::IsAnyBlockingWindowOpened()) {
				return false;
			}
			return std::ranges::none_of(ui->menuStack, [](const auto& a_menu) { return a_menu && a_menu->UsesCursor(); });
		}
	}

	void InstallEarly()
	{
		MH_Initialize();
		const auto target = GetMenuFrameworkFunction<void*>("RegisterHudElement");
		if (!target) {
			REX::INFO("SKSE Menu Framework is not loaded yet, its HUD widgets can't be listed");
			return;
		}
		if (MH_CreateHook(target, reinterpret_cast<void*>(&RegisterHudHook), reinterpret_cast<void**>(&registerHud)) != MH_OK || MH_EnableHook(target) != MH_OK) {
			REX::ERROR("Can't hook RegisterHudElement");
		}
	}

	void Install()
	{
		const auto game = reinterpret_cast<std::uintptr_t>(GetModuleHandleA(nullptr));
		const auto headers = reinterpret_cast<const IMAGE_NT_HEADERS*>(game + static_cast<std::uintptr_t>(reinterpret_cast<const IMAGE_DOS_HEADER*>(game)->e_lfanew));
		gameBegin = game;
		gameEnd = game + headers->OptionalHeader.SizeOfImage;

		const auto data = RE::BSGraphics::Renderer::GetRendererDataSingleton();
		if (!data || !data->context) {
			REX::ERROR("No renderer, overlay widgets can't be controlled");
			return;
		}
		constexpr std::size_t kDrawIndexedSlot = 12;
		const auto            vtable = *reinterpret_cast<void***>(data->context);
		const auto            target = vtable[kDrawIndexedSlot];
		if (MH_CreateHook(target, reinterpret_cast<void*>(&DrawIndexedHook), reinterpret_cast<void**>(&drawIndexed)) != MH_OK || MH_EnableHook(target) != MH_OK) {
			REX::ERROR("Can't hook DrawIndexed, overlay widgets can't be controlled");
		}
	}

	void Sync(Manager& a_manager, float a_delta)
	{
		gameplay = InGameplay();
		lastSync = GetTickCount64();

		const std::scoped_lock lock{ mutex };
		for (const auto& pointer : sources) {
			auto& source = *pointer;
			source.age += a_delta;
			source.baseVertex = -1;  // the next draw starts a new frame
			if (source.age > kStillThere) {
				continue;  // not drawing now
			}
			const auto menu = std::string{ Core::kOverlayMenu };
			const auto path = "/" + source.name;
			const auto file = source.name + ".dll";
			if (!source.element) {
				source.element = a_manager.Find(menu, path, source.name, file, nullptr);
			}
			++source.element->clips;
			if (source.drawn != source.before) {
				source.element->changed = 5.0f;
			}
			source.before = std::exchange(source.drawn, 0);
			source.opacity = source.element->opacity;

			for (auto& window : source.windows) {
				window.age += a_delta;
				if (!window.element && window.frames >= kSettled) {
					window.listed = true;
					// Use the entry from an earlier session if there is one in the same place.
					for (const auto part : source.element->parts) {
						if (const auto known = Core::ParseRegion(part->name); known && known->Near(window.region)) {
							window.element = part;
							break;
						}
					}
					if (!window.element) {
						const auto key = Core::RegionKey(window.region);
						window.element = a_manager.Find(menu, path + '/' + key, key, file, source.element);
					}
					window.element->label = Core::WindowLabel(window.region);
				}
				if (window.element) {
					window.opacity = window.element->opacity;
					if (window.age < kStillThere) {
						++window.element->clips;
					}
				}
			}
		}
	}

	void Release()
	{
		const std::scoped_lock lock{ mutex };
		for (const auto& source : sources) {
			source->opacity = 1.0f;
			for (auto& window : source->windows) {
				window.opacity = 1.0f;
			}
		}
	}
}
