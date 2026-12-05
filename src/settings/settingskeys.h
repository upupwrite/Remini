#ifndef SETTINGSKEYS_H
#define SETTINGSKEYS_H

#define EDITOR_ROOT "/editor"
#define WORKSPACEROOT "/workspace"
#define APPEARANCEROOT "/appearance"
// Centralized hierarchical keys for QSettings.
namespace SettingsKeys
{
inline constexpr char Editor[] = EDITOR_ROOT;
inline constexpr char Workspace[] = WORKSPACEROOT;
inline constexpr char Appearance[] = APPEARANCEROOT;
inline constexpr char FontFamily[] = EDITOR_ROOT "/font/family";
inline constexpr char FontSize[] = EDITOR_ROOT "/font/size";
inline constexpr char FontStretch[] = EDITOR_ROOT "/font/stretch";
inline constexpr char FontWeight[] = EDITOR_ROOT "/font/weight";
inline constexpr char MarkdownEnabled[] = EDITOR_ROOT "/markdown/enabled";
inline constexpr char LineWrapEnabled[] = EDITOR_ROOT "/lineWrap/enabled";
inline constexpr char TableHoverMode[] = EDITOR_ROOT "/tableHover/mode";
inline constexpr char WorkspaceRootPath[] = WORKSPACEROOT "/rootPath";
inline constexpr char Theme[] = APPEARANCEROOT "/theme";
}  // namespace SettingsKeys

#undef EDITOR_ROOT
#undef WORKSPACEROOT
#undef APPEARANCEROOT

#endif  // SETTINGSKEYS_H
