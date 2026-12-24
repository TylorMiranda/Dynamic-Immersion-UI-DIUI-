#include "Manager.h"

namespace DIUI
{
	using Core::Mode;
	using Core::Situation;

	namespace
	{
		constexpr float kMaxStep = 0.1f;         // time spent in menus doesn't count as time shown
		constexpr float kScanInterval = 2.0f;
		constexpr float kFastScanInterval = 0.15f;  // TrueHUD makes and removes bars all the time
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
		element->origin = a_file;
		element->kind = Core::Classify(a_menu, a_path, a_name, a_file);
		element->label = element->kind.label;
		element->parent = a_parent;
		if (a_parent) {
			element->kind.set = a_parent->kind.set;
			element->label = Core::Readable(a_name);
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

	void Manager::Scan(Movie& a_movie)
	{
		RE::GFxValue root;
		if (!a_movie.view->GetVariable(&root, "_root") || !root.IsDisplayObject()) {
			return;
		}
		++_scan;
		_budget = kScanBudget;
		Walk(a_movie, root, "/", "/", a_movie.menu, Core::FileStem(Text(root, "_url")), nullptr, 0);
		std::erase_if(a_movie.clips, [&](const auto& a_clip) { return a_clip->seen != _scan; });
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
				a_movie.clips.push_back(std::move(clip));
			}
			// Numbered clips come and go too quickly for settings on their parts to be useful.
			if (a_depth >= kMaxPartDepth || a_path.ends_with('#')) {
				return;
			}
		}

		for (auto& child : Children(a_clip, a_target)) {
			if (Core::IsAnonymous(child.name)) {
				continue;
			}
			auto file = Core::FileStem(Text(child.value, "_url"));
			if (file.empty()) {
				file = a_file;
			}
			auto name = Core::StableName(child.name);
			if (name == "#") {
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
			bool        asked = false;  // shown because of a situation or a key, not just left to its owner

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
					show = asked || (choice.situations & Bit(Situation::kOwnerDecides));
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
				element.raise = (element.kind.flags & Core::kRaise) != 0;
			} else if (element.fader.Hidden() || show) {
				element.raise = false;
			}
		}
	}

	void Manager::Apply(Clip& a_clip)
	{
		auto& element = *a_clip.element;
		++element.clips;
		if (!element.choice.on || element.choice.mode == Mode::kWithParent) {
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
			if (movie->scanTimer <= 0.0f && !scanned) {
				movie->scanTimer = movie->menu == "TrueHUD"sv ? kFastScanInterval : kScanInterval;
				Scan(*movie);
				scanned = true;
			}
		}
		// Elements are still listed while paused, so they can be set up first.
		if (!settings.enabled || !standDown.empty()) {
			ReleaseAll();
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
				Apply(*clip);
			}
		}
		for (auto& peek : _peeks) {
			peek.Update(delta);
		}
	}

	void Manager::OnKey(std::uint32_t a_code)
	{
		if (a_code == 0) {
			return;
		}
		const auto lock = Lock();
		if (!settings.enabled || !standDown.empty()) {
			return;
		}
		for (std::size_t i = 0; i < settings.keys.size(); ++i) {
			if (settings.keys[i] != a_code) {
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
