# Desktop guide

CaspianOS combines a macOS-style global menu bar with a Windows-style Start
menu, taskbar, and window controls.

## Menus and windows

- Press the system/Windows key to toggle Start. Use arrow keys to choose an
  app, press Tab to move to the power controls, and press Enter to activate.
- Press F10 to enter the global menu bar. Use Left/Right to choose a menu,
  Up/Down to select an item, and Enter to activate it. Press Escape to close
  an open menu or panel. Alt+Tab cycles through open windows, restoring and
  focusing minimized windows as needed.
- The top bar follows the focused app. Its app menu exposes Settings,
  minimize/maximize/close, and About actions for that window; when no window is
  focused it provides system and power actions. File, View, Window, and Help
  provide app launches, display settings, window actions, and help.
- The Window menu can minimize or restore all windows, or focus a specific one.
- Window controls are at the right of each title bar. Double-click the title
  bar or drag a window to the top edge to maximize; use the maximize button
  again to restore its previous size.
- The Dock combines the Windows-style Start launcher and running-window
  buttons with macOS-inspired pinned app icons. Choose **Bottom**, **Left**, or
  **Right** under Settings > Appearance > Dock Position; the choice is stored
  as `dock=` in `etc/desktop.conf`, and window placement/maximize bounds adapt
  to keep the Dock clear.
- The bottom Dock shows window titles; side Docks use compact app icons. If a
  side Dock has more pinned apps or windows than fit, use Start, Alt+Tab, or the
  global Window menu to reach the remaining apps/windows.
- Click a pinned icon to launch its app, focus it, restore it, or minimize it
  when already focused.
  Click a focused window button to minimize it. Right-click a Start tile or
  taskbar app/window to pin or unpin it. Pin choices are stored in
  `etc/desktop.conf`.
- The taskbar clock shows local time. Click the calendar icon in the top bar
  for the Today panel, quick links to Calendar, Clock, and Settings, and the
  latest notification. Saved settings and taskbar pin changes show a transient
  notification.

## Settings

The default display timezone is **UTC+03:30**. The RTC remains in UTC; the
desktop, login screen, clock, and Calendar display local time and date. Region
settings adjust the offset in 30-minute steps. Existing `tz=` settings remain
supported; the more precise `tzmin=` value is used for newly saved settings.

Wallpaper settings include ten built-in designs—Midnight, Aurora, Nebula,
Graphite, Dawn, Ocean, Sunset, Forest, Alpine, and Desert—plus the custom
gradient editor. Theme, accent, wallpaper, timezone, and taskbar pins are saved
in `etc/desktop.conf`.

Files opens the user's Home folder with Desktop, Documents, Downloads, Music,
Pictures, Public, and Videos places. Use **New File** to create an empty
document in the current folder; the selection is opened in Notepad, and empty
files remain available after a reboot. The shell also provides `touch`,
`mkdir`, `write`, `append`, `cp`, `mv`, and `rm`.

## Rendering behavior

Pointer motion over empty desktop space redraws and presents only the cursor's
old and new rectangles. Menubar and taskbar updates are limited to their bands;
clock and focused-window content refresh independently. Batched framebuffer
updates merge overlapping rectangles, and larger anti-aliased glyph masks are
cached after their first draw. The desktop still recomposes the full scene for
changes that affect stacking, window placement, or open overlays.
