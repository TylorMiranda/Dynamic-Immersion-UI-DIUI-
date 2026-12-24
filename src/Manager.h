#pragma once

#include "Core/Catalog.h"
#include "Core/Fade.h"
#include "Settings.h"
#include "Watcher.h"

namespace DIUI
{
	struct Element
	{
		std::string           id;      // "<menu>:<path>", stable between sessions
		std::string           label;   // shown in the menu
		std::string           name;    // as the scanner saw it
		std::string           origin;  // SWF or DLL it comes from
		Core::Kind            kind;
		Core::Choice          automatic;  // what DIUI picked
		Core::Choice          choice;     // what is in effect
		Element*              parent{ nullptr };
		std::vector<Element*> parts;
		std::size_t           clips{ 0 };  // how many clips on screen use this setting now

		// runtime
		Core::Fader fader;
		float       linger{ 0.0f };
		float       changed{ 0.0f };
		float       opacity{ 1.0f };
		bool        raise{ false };
	};

	// Finds the on-screen elements and drives their opacity.
	// Tick runs on the game thread, the menu on the render thread; both hold Lock().
	class Manager
	{
	public:
		static Manager& Get();

		[[nodiscard]] std::unique_lock<std::mutex> Lock() { return std::unique_lock{ _mutex }; }

		void Tick();
		void BeforeDisplay(RE::GFxMovieView* a_view);
		void LoadFound();
		void OnKey(std::uint32_t a_code);
		void Reset();

		// Call these with Lock() held.
		void                                                        Changed(Element& a_element);
		void                                                        ResetAll();
		[[nodiscard]] const std::vector<std::unique_ptr<Element>>& Elements() const { return _elements; }
		[[nodiscard]] Core::Situations                              Now() const { return _now; }

		Settings    settings;
		std::string overriding;  // other HUD mods being overridden, for the menu

		// For the overlay code, which keeps its own windows. Lock() held.
		Element* Find(const std::string& a_menu, const std::string& a_path, const std::string& a_name, const std::string& a_file, Element* a_parent);

	private:
		struct Clip
		{
			std::string        target;  // real path inside the movie
			RE::GFxValue       value;
			Element*           element{ nullptr };
			Core::OpacityTrack track;
			double             pauseFrame{ -1.0 };
			bool               held{ false };
			std::uint64_t      content{ 0 };
			std::uint32_t      seen{ 0 };
			bool               part{ false };
		};

		struct Movie
		{
			std::string                        menu;
			RE::GPtr<RE::GFxMovieView>         view;   // must outlive the clips
			std::vector<std::unique_ptr<Clip>> clips;  // destroyed before view
			float                              scanTimer{ 0.0f };
			float                              deepTimer{ 0.0f };
			bool                               alive{ false };
		};

		void     SyncMovies();
		void     Scan(Movie& a_movie, bool a_deep);
		void     Walk(Movie& a_movie, RE::GFxValue& a_clip, const std::string& a_target, const std::string& a_path, const std::string& a_name, const std::string& a_file, Element* a_parent, int a_depth);
		void     SaveFound();
		void     Decide(float a_delta);
		void     Apply(Clip& a_clip);
		void     Release(Clip& a_clip);
		void     ReleaseAll();
		void     CheckContent();

		std::mutex                                 _mutex;
		std::vector<std::unique_ptr<Element>>      _elements;
		std::unordered_map<std::string, Element*>  _byId;
		std::vector<std::unique_ptr<Movie>>        _movies;
		std::unordered_map<std::string, bool>      _offLimits;
		std::array<Core::Peek, Core::kSetCount>    _peeks;
		Watcher                                    _watcher;
		Core::Situations                           _now{ 0 };
		std::chrono::steady_clock::time_point      _last;
		std::uint32_t                              _scan{ 0 };
		int                                        _budget{ 0 };
		bool                                       _deep{ true };
		bool                                       _foundChanged{ false };
		float                                      _foundTimer{ 0.0f };
		float                                      _contentTimer{ 0.0f };
	};
}
