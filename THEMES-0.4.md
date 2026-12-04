# FocusDesk 0.4 — app-wide themes

Choose Settings → Appearance → Theme → Light or Dark. The change applies immediately to the sidebar, dashboard, focus sessions, activity tables, settings, calendar, task pane, event/task editors, and Qt dialogs. Your preference is saved for the next launch. Calendar events retain their colors, with contrasting text in both themes.

Changing themes preserves open drafts and running focus sessions. Google permissions and account connections are unchanged. Quit the older app through its tray menu before opening version 0.4; the existing sibling data folder is reused automatically.

Validation: core, UI, weekly-calendar and editor test suites passed. UI tests cover all pages, an open editor, theme persistence after restart, and focus-session continuity. Rendered light/dark previews were checked visually. The unchanged live Google OAuth backend was not retested for this theme-only update.
