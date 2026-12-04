# FocusDesk 0.9.2

A Windows C++20 / Qt 6 development build for local activity tracking, focus timers, Google Calendar and Google Tasks. The interface is English. Documents named 0.3–0.8 describe historical releases; use this guide for current behavior.

## Install and migrate

**Single-file edition:** `FocusDesk.exe` can be copied and opened on its own. It contains the application, Qt libraries/plugins, Microsoft C++ runtime, and third-party notices/sources. It automatically extracts a versioned runtime into `%LOCALAPPDATA%/FocusDesk/runtime/`, checks SHA-256 hashes before launch, and repairs missing or modified bundled files. No installer wizard, administrator rights, Qt installation, PowerShell or external extractor is needed. The first launch takes longer. Your profile remains in `%LOCALAPPDATA%/FocusDesk`, separate from the replaceable runtime. This is a self-extracting distribution; Qt remains dynamically linked internally.

Run FocusDesk-Setup.exe for a per-user installation, or extract the portable ZIP and keep its executable, DLLs and plugins together. Quit earlier versions through the tray first. The first-run screen offers a fresh profile or import of an earlier FocusDesk **data folder**. Import retains the database, preferences, Calendar queue and Credential Manager identity on this computer. Original profile files remain intact.

The default profile is `%LOCALAPPDATA%/FocusDesk`, separate from program files. `--data-dir` selects a specific profile. Closing the window hides to the tray; Quit stops tracking. Activity capture requires consent and can be paused.

## Measurements

- **Observed apps:** captured foreground-application time.
- **Session time:** work timer time, excluding pauses and breaks. It can overlap observed time; do not add them together.
- **Manual time:** away intervals assigned after returning.
- **Estimated productive:** recorded intervals with a productive, unrestricted effective category, including productive manual intervals. This estimates category use, not completed work.

Finishing a timer never replaces categories or adds productive credit. Existing 0.8 data uses these corrected reporting semantics without deleting observations. Charts, trends, heatmap and daily goals use category-based estimates. CSV respects the selected period, category and record view; session time ignores category filters. Calendar entries remain timer records rather than proof of productivity.

## Settings

Settings separates General, Focus and rules, Categories, and Data and updates. Focus settings separate window rules, idle time, protection, and goals/alerts.

Strict Mode is opt-in and protects running work sessions immediately, with an optional 0–30 minute preparation period. Pauses and breaks are excluded. Minimizing is the default; normal close may prompt the other app to save. Windows accepting an intervention request does not prove a window closed. Attempts are audited.

In Protection, choose **Block distractions (minimize every attempt)** to keep restricting foreground windows, including repeated attempts to reopen the same window. Choose the apps using restricted categories in Settings → Categories and assignments in Activity. Block uses Windows minimization, not process termination, a website firewall or prevention of background audio.

**Show a pop-up when a distraction is blocked** controls an independent, non-modal reminder. Customize its plain-text message (up to 500 characters). Turning it off leaves blocking active and silent; timer notification and sound settings are separate. One pop-up is reused and messages for the same app are limited to once every 15 seconds. Pausing/finishing a session or disabling protection/pop-ups dismisses it. Windows may deny a restriction request; the reminder and timeline distinguish a request from a denial.

Title rules override application categories. Higher priority wins; ties use the lowest rule ID. Choose an example or enter a keyword; wildcard/regex editing remains available. A live explanation identifies the category and rule used for the last external window. Titles are evaluated transiently and never stored. Keystrokes, mouse coordinates, screenshots and page contents are not recorded.

The idle threshold (for example, 15 minutes) determines when an absence is detected, not how it is split. Three uninterrupted hours away produce one three-hour block and one question on return, including the initial threshold period. Locked/suspended desktop input does not end an absence. Each new return prompts only for the block that just ended; older blocks left for Later stay saved and can be reopened with Classify pending blocks. Deferred blocks do not automatically reopen on application startup. On return from idle time, assign the entire block, discard it or leave it pending. The timer remains paused until resumed manually. Deleting an additional category moves its references to the core Neutral category without deleting history. The three core categories are protected.

## Google

Open Calendar → Connections → Guided Google setup. Existing configurations/connections are reused. Choose permissions, sign in in the system browser, then choose calendars/lists. The project's Tasks API must be enabled for Google Tasks.

Advanced setup guides Desktop OAuth JSON import for personal development. A publisher can build with `-DFOCUSDESK_OAUTH_JSON=/path/to/desktop-client.json` so new users need no Cloud configuration. Embed only an app-client configuration, never user tokens. A public build still requires the publisher's Google project, enabled APIs, consent configuration and any required Google verification. No publisher identity has been fabricated or authorized here.

Sessions of at least ten effective minutes remain eligible for Calendar logging. Longer sessions ask for an optional title before durable queuing. Stable event IDs prevent duplicate creation. OAuth uses browser consent, PKCE and a state-checked loopback callback. Refresh tokens/configuration use Windows Credential Manager; access tokens stay in memory.

## Backup and recovery

Daily consistent SQLite snapshots are kept in `backups/`, retaining fourteen daily copies. They run on profile opening and are checked every six hours. Manual backup runs on the repository worker. Database backups include history, categories and sessions; they exclude preferences, Calendar cache/unsent changes and Google credentials. Keep the full profile separately when moving computers and treat backups as private.

Restore validates the backup, restarts the app and saves a safety copy first. A damaged database can be restored while retaining its damaged bytes. The profile lock prevents concurrent app instances. Restoration does not roll back changes already sent to Google. The database is not encrypted, and activity-history retention is manual.

## Updates and rollback

The installer stores versioned program folders, retaining earlier installed versions for manual rollback. The profile is separate. This release retains schema version 4 and adds compatible indexes; check compatibility before downgrading any future schema.

Choose an offline release manifest in Settings, or Check for updates when the publisher configures an HTTPS feed in `publisher.json` beside the executable. Version, filename, HTTPS URL, size and SHA-256 checks precede installation. A successful database backup is required before launching an update. No public feed or code-signing certificate has been provisioned here. A checksum from a trusted source does not replace publisher signing.

## Validation

Tests cover timers, pauses, migrations, deletion, title-only interruptions, distinct activity/session accounting, healthy/corrupt restoration, checkpoint coalescing, update manifests, simulated OAuth/APIs, scheduling and real Qt widgets. A reproducible 365-day/292,000-record fixture measures monthly reports and annual heatmaps. See the packaged test report and benchmark JSON.

Synthetic history is not months of physical-machine use. Native vault/foreign-window tests can skip under Windows restrictions. Google HTTP responses are synthetic; no validation write is made to a real account. Installer extraction is tested in isolated portable mode, not certified across all clean Windows installations. Prolonged lock/suspend, CPU, memory and battery testing still require field trials. No telemetry or crash-upload service is enabled.

## Build and publish

Requires Qt 6.8+ Widgets, Sql/SQLite, Network, Multimedia, Charts and Test; MSVC x64; Windows SDK; and CMake 3.24+. Use an x64 Native Tools prompt:

```bat
cmake -S . -B build -G "NMake Makefiles" -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=C:/Qt/6.8.3/msvc2022_64
cmake --build build
ctest --test-dir build --output-on-failure
cmake --install build --prefix C:/FocusDesk-package
```

Put Qt runtime DLLs on PATH for tests; GUI suites use the offscreen platform. Compile `installer/FocusDesk.iss` with Inno Setup, passing `/DAppSource=absolute-package-path`. Its `/PORTABLE=1` test mode avoids shortcuts/registry registration. The publisher template is `installer/publisher.example.json`. A release manifest contains `version`, `file`, `sha256`, and, online, an HTTPS `url`; the publisher hosts its feed.

To build the single-file edition from an x64 MSVC developer prompt, run:

```bat
python installer/build_single_file.py --package C:/FocusDesk-package --output C:/dist/FocusDesk.exe --build-dir build-single-file --crt-dir "C:/path/to/VC/Redist/MSVC/version/x64/Microsoft.VC145.CRT"
python tests/single_file_smoke.py --exe C:/dist/FocusDesk.exe --work C:/isolated/single-file-test
```

The bootstrap uses the Windows cabinet API and a static MSVC runtime. Use the redistributable CRT directory corresponding to your MSVC toolchain; the folder name may differ between toolchains. `--single-file-cache <absolute-directory>` overrides the extraction cache, `--single-file-verify` verifies/prepares it without opening the app, and `--single-file-wait` waits for the app and returns its exit code. Other command-line arguments are forwarded with Windows quoting.

Core ownership: `domain.h` defines time/report data; `platform.*` wraps Windows; repositories own worker-thread persistence/reports; `profile_storage.*` handles backups; controllers coordinate capture; `google_calendar.*` handles OAuth/APIs/queues; `google_setup.*` supplies onboarding; `maintenance_widget.*` handles recovery/updates.

Qt 6.8.3 is dynamically linked. Qt Charts has GPLv3/commercial terms; other modules retain their applicable options. Matching Qt source archives, licenses and notices accompany the package. Read THIRD-PARTY-NOTICES.md before redistribution. Microsoft runtime components retain their own terms. No public license or signing identity for original FocusDesk code is chosen on the user's behalf.
