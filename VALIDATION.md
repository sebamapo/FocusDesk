# Validation for FocusDesk 0.9.2

- Windows Release build: passed (MSVC, Qt 6.8.3).
- Context (15 cases), core, UI, week-view and editor test suites: passed.
- Idle regressions: a simulated three-hour absence at a 15-minute threshold emits one return question, displays 03:00:00 and saves exactly one full-duration manual record. Older pending questions are not replayed after another absence or restart; explicit review remains available. Locked/suspended and stale raw-input events do not end the block.
- New UI/controller tests: repeated block attempts, silent blocking, custom plain-text messages, pop-up rate limiting, one non-modal pop-up, dismissal on pause/disable, and saved preferences: passed.
- Packaged app: starts from outside its folder with no Qt directory on PATH; light/dark Protection previews render successfully.
- Single-file distribution: starts from a directory containing only its EXE with a clean PATH, including spaces/Unicode in paths. First extraction, cached verification, repair of missing/modified DLLs, and actual Qt application rendering passed. Qt and app-local Microsoft C++ runtimes are embedded. Native bootstrap imports only Windows system libraries.
- Previous Calendar validation (unchanged integration): 19 cases passed, 2 loopback OAuth cases failed because the test client could not connect to its localhost callback in this sandbox. Native Credential Manager round-trip skipped because access is denied. These integration checks still need an unrestricted Windows session. Google API requests otherwise use synthetic responses; no live calendar write was made.

Block repeatedly requests minimization of restricted foreground windows; it does not terminate processes, stop background audio, or isolate individual browser tabs. The Windows intervention may be denied. Existing title rules and category attributes determine restrictions. The new pop-up is independent of timer audio and native desktop notifications.
