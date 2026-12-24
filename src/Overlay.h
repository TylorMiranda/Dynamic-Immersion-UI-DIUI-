#pragma once

namespace DIUI
{
	class Manager;
}

// Widgets that mods draw themselves with ImGui, straight to the screen and outside the game's UI.
// Two routes: a private copy of ImGui inside the mod's DLL, or SKSE Menu Framework's shared one.
namespace DIUI::Overlay
{
	void InstallEarly();  // before other plugins register with SKSE Menu Framework
	void Install();       // once the renderer is up

	// Lists what has been drawn and passes on the opacities. Manager lock held.
	void Sync(Manager& a_manager, float a_delta);
	void Release();
}
