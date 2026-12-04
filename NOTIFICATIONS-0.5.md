# FocusDesk 0.5 — timer sounds and desktop notifications

Open Settings → Notifications & audio:

- Enable Timer Sounds controls a brief original WAV chime played once with QSoundEffect. It respects Windows output volume, mute and the app's Volume Mixer level.
- Enable Desktop Notifications independently controls native Windows notifications. The toast includes the FocusDesk icon, completion title and message. Clicking it dismisses the alert and opens the focus page, restoring the window from the tray or a minimized state.
- Test timer alerts uses the current settings. With both switches off it is silent and shows no desktop alert. Preferences persist across restarts. Turning sounds off stops a chime already playing; turning notifications off clears existing FocusDesk notifications for this profile.

Countdown and Pomodoro work timers alert only when they reach zero. Manual Finish, Cancel and pause do not generate a completion alert. Open-ended sessions have no automatic completion. The Break timer (Focus session → mode → Break) defaults to five minutes; choose a duration and begin it manually. Breaks have the same completion alerts and are excluded from session-work totals. No work/break cycle starts automatically.

## Windows implementation

QSystemTrayIcon::showMessage is used on other platforms. In Qt 6.8.3 its Windows implementation calls Shell_NotifyIcon without a silent flag and does not provide persistent Action Center activation registration. FocusDesk therefore uses Windows WinRT ToastNotification on Windows, with silent toast audio and a separately controlled QSoundEffect. This avoids a second system sound or a sound when timer audio is disabled. QSoundEffect uses the native Windows audio backend; no FFmpeg runtime is required.

The portable app registers its own per-user AppUserModelID, COM activation handler and a profile-specific FocusDesk Start Menu shortcut. These registrations are limited to the current user and let Action Center reopen the correct data profile. Moving the portable folder requires launching the app again to refresh its registered executable path. Registrations and the shortcut remain after quitting; no background process remains. The executable must remain available for old notifications to reopen it.

Windows controls banner position, notification-center retention, Do Not Disturb and app notification permissions. FocusDesk does not bypass these preferences. A disabled or unavailable notification service does not interrupt the timer; the Settings alert status explains delivery failure. Audio devices can be absent or muted without preventing timer completion.

References: [Qt tray implementation](https://github.com/qt/qtbase/blob/v6.8.3/src/plugins/platforms/windows/qwindowssystemtrayicon.cpp), [Microsoft desktop toast activation sample](https://github.com/microsoft/Windows-classic-samples/blob/main/Samples/DesktopToasts/CPP/DesktopToastsSample.cpp), [QSoundEffect](https://doc.qt.io/qt-6/qsoundeffect.html).

## Validation

Automated tests cover natural work/break completion exactly once; no completion alert for manual finish, cancellation, pause or open-ended work; all four sound/desktop setting combinations; setting persistence; desktop-delivery failure; activation dispatch and window restoration; XML escaping, silent native payload and icon; decoding the bundled WAV without playing it; and exclusion of breaks from focus totals. Existing core, theme, weekly calendar and editor suites are rerun.

The packaged app is smoke-tested with its bundled Qt libraries. Actual speaker audibility, Windows banner appearance, Action Center retention and clicking a real Windows notification require an interactive check using Test timer alerts; these are not claimed as verified by the offscreen tests. The unchanged live Google OAuth backend is not retested for this release.
