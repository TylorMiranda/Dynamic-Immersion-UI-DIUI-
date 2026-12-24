#include "Manager.h"

#include "Overlay.h"
#include "Override.h"

namespace DIUI
{
	using Core::Mode;
	using Core::Situation;

	namespace
	{
		constexpr float kMaxStep = 0.1f;         // time spent in menus doesn't count as time shown
		constexpr float kScanInterval = 0.15f;  // top level only: catches widgets that appear mid-game
		constexpr float kDeepInterval = 4.0f;   // every part of every element
		constexpr auto  kFoundPath = "Data/SKSE/Plugins/DIUI_Found.txt";
		constexpr float kContentInterval = 0.5f;
		constexpr float kContentTime = 5.0f;
		constexpr int   kMaxPartDepth = 3;
		constexpr int   kScanBudget = 1500;  // clips visited per scan of one movie

		std::string Text(const RE::GFxValue& a_clip, const char* a_member)
		{
			RE::GFxValue value;
			if (a_clip.GetMember(a_member, &value) && value.IsString()) {
				if (const auto text = value.GetString()) {
					return text;
				}
			}
			return {};
		}

		double Number(const RE::GFxValue& a_clip, const char* a_member)
		{
			RE::GFxValue value;
			return a_clip.GetMember(a_member, &value) && value.IsNumber() ? value.GetNumber() : -1.0;
		}

		std::string Join(const std::string& a_base, std::string_view a_name)
		{
			std::string out = a_base;
			if (out.empty() || out.back() != '/') {
				out += '/';
			}
			out += a_name;
			return out;
		}

		struct Child
		{
			std::string  name;
			RE::GFxValue value;
		};

		// Scripts keep extra variables that point at clips (HealthMeterAnim is really Health, _parent goes back up).
		// A clip's _target is its real path, so only the entry that matches it is a child.
		std::vector<Child> Children(const RE::GFxValue& a_clip, const std::string& a_target)
		{
			std::vector<Child> found;
			a_clip.VisitMembers([&](const char* a_name, const RE::GFxValue& a_value) {
				if (a_name && a_value.IsDisplayObject()) {
					found.push_back({ a_name, a_value });
				}
			});
			std::erase_if(found, [&](const Child& a_child) { return Text(a_child.value, "_target") != Join(a_target, a_child.name); });
			return found;
		}

		bool Allowed(const RE::IMenu& a_menu)
		{
			using Flag = RE::UI_MENU_FLAGS;
			return a_menu.menuFlags.none(Flag::kPausesGame, Flag::kApplicationMenu, Flag::kInventoryItemMenu, Flag::kFreezeFrameBackground, Flag::kModal);
		}

		// TrueHUD names enemy bars, boss bars and damage numbers by bare number, in one container.
		std::string NumberedName(const std::string& a_menu, const RE::GFxValue& a_clip)
		{
			if (a_menu == "TrueHUD"sv) {
				if (a_clip.HasMember("uBossResourcesMode")) {
					return "BossBar_#";
				}
				if (a_clip.HasMember("uDisplayIndicator")) {
					return "InfoBar_#";
				}
				if (a_clip.HasMember("bSpecial")) {
					return "FloatingText_#";
				}
			}
			return "#";
		}

		void Mix(std::uint64_t& a_hash, std::uint64_t a_value) { a_hash = (a_hash ^ a_value) * 0x100000001B3ull; }

		// Text, frames and visibility. Opacity is left out because DIUI changes it.
		void HashContent(const RE::GFxValue& a_clip, const std::string& a_target, int a_depth, int& a_budget, std::uint64_t& a_hash)
		{
			if (--a_budget < 0) {
				return;
			}
			Mix(a_hash, std::hash<std::string>{}(Text(a_clip, "text")));
			RE::GFxValue visible;
			Mix(a_hash, a_clip.GetMember("_visible", &visible) && visible.IsBool() && visible.GetBool() ? 1 : 0);
			Mix(a_hash, static_cast<std::uint64_t>(static_cast<std::int64_t>(Number(a_clip, "_currentframe"))));
			if (a_depth > 0) {
				for (const auto& child : Children(a_clip, a_target)) {
					HashContent(child.value, Join(a_target, child.name), a_depth - 1, a_budget, a_hash);
				}
			}
		}
	}

	Manager& Manager::Get()
	{
		// Never destroyed: at exit the game's UI heap is already gone, and freeing clips then would crash.
		static auto* instance = new Manager;
		return *instance;
	}

	// Elements

	Element* Manager::Find(const std::string& a_menu, const std::string& a_path, const std::string& a_name, const std::string& a_file, Element* a_parent)
	{
		const auto id = a_menu + ':' + a_path;
		if (const auto it = _byId.find(id); it != _byId.end()) {
			return it->second;
		}

		auto element = std::make_unique<Element>();
		element->id = id;
		element->name = a_name;
		element->origin = a_file;
		element->kind = Core::Classify(a_menu, a_path, a_name, a_file);
		element->label = element->kind.label;
		element->parent = a_parent;
		if (a_parent) {
			element->kind.set = a_parent->kind.set;
			const auto region = a_menu == Core::kOverlayMenu ? Core::ParseRegion(a_name) : std::nullopt;
			element->label = region ? Core::WindowLabel(*region) : Core::Readable(a_name);
			element->automatic.mode = Mode::kWithParent;
		}
		element->automatic.situations = element->kind.situations;
		element->choice = element->automatic;
		if (const auto it = settings.choices.find(id); it != settings.choices.end()) {
			element->choice = it->second;
			if (!a_parent && element->choice.mode == Mode::kWithParent) {
				element->choice.mode = Mode::kDynamic;
			}
		}
		element->fader = Core::Fader{ 1.0f };  // start from what is on screen and fade from there

		if (!a_parent) {
			REX::INFO("Found {} [{}] in {}, shows: {}{}", element->label, id, a_file, Core::ToText(element->automatic), element->kind.known ? "" : " (not recognised)");
		}
		const auto raw = element.get();
		_byId.emplace(id, raw);
		_foundChanged = true;
		if (a_parent) {
			a_parent->parts.push_back(raw);
		}
		_elements.push_back(std::move(element));
		return raw;
	}

	void Manager::Changed(Element& a_element)
	{
		if (a_element.choice == a_element.automatic) {
			settings.choices.erase(a_element.id);
		} else {
			settings.choices[a_element.id] = a_element.choice;
		}
		settings.Save();
	}

	void Manager::ResetAll()
	{
		settings.choices.clear();
		for (const auto& element : _elements) {
			element->choice = element->automatic;
		}
		settings.Save();
	}

	// Scanning

	void Manager::SyncMovies()
	{
		for (const auto& movie : _movies) {
			movie->alive = false;
		}
		const auto ui = RE::UI::GetSingleton();
		for (const auto& [name, entry] : ui->menuMap) {
			const auto& menu = entry.menu;
			if (!menu || !menu->uiMovie || !Allowed(*menu) || std::ranges::none_of(ui->menuStack, [&](const auto& a_open) { return a_open.get() == menu.get(); })) {
				continue;
			}
			const auto [verdict, isNew] = _offLimits.try_emplace(name.c_str(), false);
			if (isNew) {
				verdict->second = Core::IsOffLimits(name.c_str());
			}
			if (verdict->second) {
				continue;
			}
			const auto it = std::ranges::find_if(_movies, [&](const auto& a_movie) { return a_movie->view.get() == menu->uiMovie.get(); });
			if (it != _movies.end()) {
				(*it)->alive = true;
				continue;
			}
			auto movie = std::make_unique<Movie>();
			movie->menu = name.c_str();
			movie->view = menu->uiMovie;
			movie->alive = true;
			_movies.push_back(std::move(movie));
		}
		std::erase_if(_movies, [](const auto& a_movie) { return !a_movie->alive; });
	}

	void Manager::Scan(Movie& a_movie, bool a_deep)
	{
		++_scan;
		_budget = kScanBudget;
		_deep = a_deep;
		// _root, and any movie that was loaded on a level above it.
		for (const auto level : { "_root", "_level1", "_level2", "_level3" }) {
			RE::GFxValue root;
			if (!a_movie.view->GetVariable(&root, level) || !root.IsDisplayObject()) {
				continue;
			}
			const bool base = level == "_root"sv;
			Walk(a_movie, root, base ? "/" : level, base ? "/"s : "/"s + level, a_movie.menu, Core::FileStem(Text(root, "_url")), nullptr, 0);
		}
		if (_budget >= 0) {  // an unfinished walk proves nothing about what is gone
			std::erase_if(a_movie.clips, [&](const auto& a_clip) { return a_clip->seen != _scan && (a_deep || !a_clip->part); });
		}
	}

	void Manager::Walk(Movie& a_movie, RE::GFxValue& a_clip, const std::string& a_target, const std::string& a_path, const std::string& a_name, const std::string& a_file, Element* a_parent, int a_depth)
	{
		if (--_budget < 0) {
			return;
		}

		Element* element = nullptr;
		if (a_parent) {
			element = Find(a_movie.menu, a_path, a_name, a_file, a_parent);
		} else {
			const auto kind = Core::Classify(a_movie.menu, a_path, a_name, a_file);
			if (kind.flags & Core::kIgnore) {
				return;
			}
			if (!(kind.flags & Core::kSplit)) {
				element = Find(a_movie.menu, a_path, a_name, a_file, nullptr);
			}
		}

		bool isNew = false;
		if (element) {
			const auto it = std::ranges::find_if(a_movie.clips, [&](const auto& a_known) { return a_known->target == a_target; });
			if (it != a_movie.clips.end()) {
				(*it)->seen = _scan;
				(*it)->element = element;
			} else {
				auto clip = std::make_unique<Clip>();
				clip->target = a_target;
				clip->value = a_clip;
				clip->element = element;
				clip->seen = _scan;
				clip->part = a_parent != nullptr;
				isNew = true;
				a_movie.clips.push_back(std::move(clip));
			}
			// Numbered clips come and go too quickly for settings on their parts to be useful.
			if (a_depth >= kMaxPartDepth || a_path.ends_with('#') || (!_deep && !isNew)) {
				return;
			}
		}

		int unnamed = 0;
		for (auto& child : Children(a_clip, a_target)) {
			auto file = Core::FileStem(Text(child.value, "_url"));
			if (file.empty()) {
				file = a_file;
			}
			auto name = Core::StableName(child.name);
			if (Core::IsAnonymous(child.name)) {
				// Flash numbers these as it makes them. Their order inside the parent is the same every time.
				name = file != a_file ? file : "Unnamed_" + std::to_string(++unnamed) + "_part";
			} else if (name == "#") {
				// SkyUI numbers its widgets by load order, so the file name is the only steady name they have.
				name = file != a_file ? file : NumberedName(a_movie.menu, child.value);
			}
			// A widget loaded into an empty holder is better described by its file than by the holder.
			const auto& shown = !element && file != a_file ? file : name;
			Walk(a_movie, child.value, Join(a_target, child.name), Join(a_path, name), shown, file, element, element ? a_depth + 1 : 0);
		}
	}

	void Manager::CheckContent()
	{
		for (const auto& movie : _movies) {
			for (const auto& clip : movie->clips) {
				auto& element = *clip->element;
				if (element.choice.mode != Mode::kDynamic || !(element.choice.situations & Bit(Situation::kContentChanged))) {
					continue;
				}
				int           budget = 60;
				std::uint64_t hash = 0xCBF29CE484222325ull;
				HashContent(clip->value, clip->target, 3, budget, hash);
				if (clip->content != 0 && clip->content != hash) {
					element.changed = kContentTime;
				}
				clip->content = hash;
			}
		}
	}

	// Showing and hiding

	void Manager::Decide(float a_delta)
	{
		for (const auto& pointer : _elements) {
			auto& element = *pointer;
			element.clips = 0;
			element.changed = (std::max)(0.0f, element.changed - a_delta);

			const auto& choice = element.choice;
			const bool  fast = element.kind.flags & Core::kFast;
			bool        show = true;
			bool        asked = false;  // shown because of a situation, a key or Always Showing
			const bool  owner = choice.mode == Mode::kDynamic && (choice.situations & Bit(Situation::kOwnerDecides));

			switch (choice.mode) {
			case Mode::kAlwaysOff:
				show = false;
				break;
			case Mode::kAlwaysShowing:
				asked = true;
				break;
			case Mode::kDynamic:
				{
					auto now = _now;
					if (element.changed > 0.0f) {
						now |= Bit(Situation::kContentChanged);
					}
					if (choice.situations & now) {
						element.linger = fast ? (std::min)(0.4f, settings.linger) : settings.linger;
					} else {
						element.linger = (std::max)(0.0f, element.linger - a_delta);
					}
					// A key press is timed exactly, so it doesn't start the linger.
					asked = element.linger > 0.0f || _peeks[static_cast<std::size_t>(element.kind.set)].Active();
					show = asked || owner;
				}
				break;
			default:
				break;
			}

			const bool peeking = _peeks[static_cast<std::size_t>(element.kind.set)].Active();
			const bool quick = fast && !peeking;
			element.fader.Update(show, a_delta, quick ? 0.15f : settings.times.in, quick ? 0.35f : settings.times.out);
			element.opacity = element.fader.Opacity();
			// Keep holding it up through the fade out, or the owner's own hiding would cut the fade short.
			if (asked) {
				// DIUI's decision beats whatever faded it out, unless its owner was asked to decide.
				element.raise = !owner || (element.kind.flags & Core::kRaise);
			} else if (element.fader.Hidden() || show) {
				element.raise = false;
			}
		}
	}

	void Manager::Apply(Clip& a_clip)
	{
		auto& element = *a_clip.element;
		if (element.choice.mode == Mode::kWithParent) {
			Release(a_clip);
			return;
		}

		RE::GFxValue::DisplayInfo info;
		if (!a_clip.value.GetDisplayInfo(&info)) {
			return;  // clip is gone, the next scan drops it
		}

		if (element.kind.flags & Core::kPauseFrame) {
			if (element.raise) {
				if (!a_clip.held || Number(a_clip.value, "_currentframe") != a_clip.pauseFrame) {
					const std::array<RE::GFxValue, 1> args{ RE::GFxValue{ "Pause" } };
					a_clip.value.Invoke("gotoAndStop", args);
					a_clip.pauseFrame = Number(a_clip.value, "_currentframe");
					a_clip.held = true;
				}
			} else if (a_clip.held) {
				a_clip.value.Invoke("PlayReverse");  // hand the meter back; it fades itself in again on the next change
				a_clip.held = false;
			}
		}

		const double current = info.GetAlpha();
		(void)a_clip.track.Observe(current);
		const double target = a_clip.track.Target(element.opacity, element.raise);
		if (std::abs(target - current) > 0.4) {
			RE::GFxValue::DisplayInfo out;
			out.SetAlpha(target);
			a_clip.value.SetDisplayInfo(out);
			a_clip.track.Wrote(target);
		} else {
			a_clip.track.Wrote(current);
		}
	}

	void Manager::Release(Clip& a_clip)
	{
		if (a_clip.track.Owned()) {
			RE::GFxValue::DisplayInfo info;
			if (a_clip.value.GetDisplayInfo(&info)) {
				RE::GFxValue::DisplayInfo out;
				out.SetAlpha(a_clip.track.Observe(info.GetAlpha()));
				a_clip.value.SetDisplayInfo(out);
			}
			a_clip.track.Release();
		}
		if (a_clip.held) {
			a_clip.value.Invoke("PlayReverse");
			a_clip.held = false;
		}
	}

	void Manager::ReleaseAll()
	{
		for (const auto& movie : _movies) {
			for (const auto& clip : movie->clips) {
				Release(*clip);
			}
		}
	}

	void Manager::Tick()
	{
		const auto lock = Lock();
		const auto time = std::chrono::steady_clock::now();
		const auto delta = std::clamp(std::chrono::duration<float>(time - _last).count(), 0.0f, kMaxStep);
		_last = time;

		SyncMovies();
		bool scanned = false;  // one movie per frame
		for (const auto& movie : _movies) {
			movie->scanTimer -= delta;
			movie->deepTimer -= delta;
			if (movie->scanTimer <= 0.0f && !scanned) {
				movie->scanTimer = kScanInterval;
				const bool deep = movie->deepTimer <= 0.0f;
				if (deep) {
					movie->deepTimer = kDeepInterval;
				}
				Scan(*movie, deep);
				scanned = true;
			}
		}
		_foundTimer -= delta;
		if (_foundChanged && _foundTimer <= 0.0f) {
			_foundTimer = 10.0f;
			_foundChanged = false;
			SaveFound();
		}

		Override::Tick(settings.enabled);
		if (!settings.enabled) {
			ReleaseAll();
			Overlay::Release();
			return;
		}

		_contentTimer -= delta;
		if (_contentTimer <= 0.0f) {
			_contentTimer = kContentInterval;
			CheckContent();
		}

		_now = _watcher.Update(delta);
		Decide(delta);
		for (const auto& movie : _movies) {
			for (const auto& clip : movie->clips) {
				++clip->element->clips;
			}
		}
		Overlay::Sync(*this, delta);
		for (auto& peek : _peeks) {
			peek.Update(delta);
		}
	}

	// The last moment before a movie is drawn, so nothing another mod wrote this frame gets on screen.
	void Manager::BeforeDisplay(RE::GFxMovieView* a_view)
	{
		const auto lock = Lock();
		if (!settings.enabled) {
			return;
		}
		const auto it = std::ranges::find_if(_movies, [&](const auto& a_movie) { return a_movie->view.get() == a_view; });
		if (it != _movies.end()) {
			for (const auto& clip : (*it)->clips) {
				Apply(*clip);
			}
		}
	}

	// Loot lists, oxygen meters, boss bars and the like only exist while they are needed.
	// Everything found once stays listed, so it can be set up at any time.
	void Manager::SaveFound()
	{
		std::ofstream file{ kFoundPath, std::ios::trunc };
		for (const auto& element : _elements) {  // parents always come before their parts
			file << element->id << '\t' << element->name << '\t' << element->origin << '\t' << (element->parent ? element->parent->id : "") << '\n';
		}
	}

	void Manager::LoadFound()
	{
		const auto    lock = Lock();
		std::ifstream file{ kFoundPath };
		std::string   line;
		while (std::getline(file, line)) {
			std::array<std::string, 4> field;
			std::size_t                at = 0;
			for (const char ch : line) {
				if (ch == '\t') {
					if (++at == field.size()) {
						break;
					}
				} else if (ch != '\r') {
					field[at] += ch;
				}
			}
			const auto colon = field[0].find(":/");
			if (at != 3 || colon == std::string::npos) {
				continue;
			}
			Element* parent = nullptr;
			if (!field[3].empty()) {
				const auto it = _byId.find(field[3]);
				if (it == _byId.end()) {
					continue;
				}
				parent = it->second;
			}
			Find(field[0].substr(0, colon), field[0].substr(colon + 1), field[1], field[2], parent);
		}
		_foundChanged = false;
		REX::INFO("{} elements known from earlier sessions", _elements.size());
	}

	void Manager::OnKey(std::uint32_t a_code)
	{
		if (a_code == 0) {
			return;
		}
		const auto lock = Lock();
		if (!settings.enabled) {
			return;
		}
		for (std::size_t i = 0; i < settings.keys.size(); ++i) {
			if (!Core::Matches(settings.keys[i], a_code)) {
				continue;
			}
			for (std::size_t set = 0; set < _peeks.size(); ++set) {
				if (i == Settings::kAllSets || i == set) {
					_peeks[set].Start(settings.times);
				}
			}
		}
	}

	void Manager::Reset()
	{
		const auto lock = Lock();
		_watcher.Reset();
		_peeks = {};
	}
}
