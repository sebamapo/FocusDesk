# Changes

## 0.9.1

- Add Block distractions to Strict Mode: retry minimization when a restricted window is reopened, with a bounded intervention rate.
- Add independently configurable distraction pop-ups and a personal reminder of up to 500 plain-text characters.
- Reuse a single non-modal pop-up; dismiss it when protection is disabled or the session pauses/ends.
- Keep silent blocking independent of timer sounds and desktop notifications.
- Audit block attempts in the daily timeline.
- Add regression tests and describe blocking behavior in the guide.

Existing profiles remain compatible. Keep the executable, Qt DLLs and plugins together, or use the installer.
