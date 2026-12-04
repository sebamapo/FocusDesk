# FocusDesk 0.6 — custom categories and Focus Mode

Open Settings → Category Management to create or rename categories. Every category has a Restrict during Focus Mode checkbox; changing it saves to SQLite and updates running Focus Mode immediately after the write succeeds. Names can contain up to 80 characters and must be unique. The initial categories are Work / Productive (allowed), Neutral (allowed), and Distracting (restricted). All three can be renamed and configured.

Assign apps using the tracked-app selector in Category Management, Change app category on Today, a double-click on a Today app row, or Categorize current app when an unclassified foreground app is detected. Uncategorized is allowed by default; choose it in the picker to remove an assignment. Rules use the executable's complete path, keeping different programs with the same executable filename separate.

During a running countdown, Pomodoro work interval or open-ended work session, the monitor checks the foreground app about once per second. A restricted category triggers a request to minimize that window and a native notification. Reopening a restricted app prompts another minimization; notifications are limited to one per app every 15 seconds. Allowed and uncategorized apps are left alone. Pausing, finishing or cancelling the work session, or choosing a Break timer, stops restrictions. FocusDesk itself remains usable. Windows desktop/shell windows are ignored, and stale foreground HWND/PID/executable identities are rechecked before minimization. No app is terminated and no document is closed.

Rules also apply when activity recording is paused or declined, using a transient foreground observation; activity history is not written in that state. Enable Desktop Notifications independently controls restriction notices as well as timer notifications. Turning desktop notifications off leaves minimization active.

The Today metric Restricted-category time counts recorded active time assigned to a category whose boolean restriction flag is currently on. Names have no effect on policy or that total. Renaming/reassigning categories updates the display of earlier activity, matching the app's existing classification behavior. A category being allowed does not prove the work was productive; it is simply unrestricted.

## Database and migration

SQLite schema version 2 stores categories(id, name, is_restricted), app_rules(app_key, category_id) with foreign keys, and apps(key, name). Activity rows reference the app identity; category names are not copied into activity logs. The controller maintains a QHash of assigned full executable paths and their restriction flags. Ordinary restriction checks do not query SQLite. Saved category/app rule changes reload the cache using Qt signals; newly observed apps update the tracked-app picker after their activity batch is committed.

On first opening a version 1 database, FocusDesk creates a consistent SQLite backup named focusdesk.sqlite.before-categories-v2-<unique-id>.sqlite beside the database, then migrates in a transaction. Existing Productive, Neutral and Distracting assignments map to the corresponding default category IDs. All activity IDs, session records and Google settings are preserved. Older builds cannot open the upgraded version 2 database; the pre-upgrade backup retains the old format. Keep using 0.6 after upgrading. Deleting local history removes app assignments, activity and sessions but keeps category definitions and their restriction settings.

## Validation and limits

Tests cover default initialization, custom names and flags, renaming, duplicate/invalid input, FK rejection and rollback, database restart, CSV/category totals, version 1 migration and its backup, category editing/picking, cached policy independent of names, immediate enforcement after committed writes, paused/break/unclassified behavior, notification throttling, and no activity writes when recording is off. Native minimizer tests reject own/invalid/stale windows; a separate opt-in Windows test targets only a dedicated blank helper process. See the packaged test reports for the actual results.

Minimization is a desktop behavior, not an application launch firewall. Windows permissions or a protected/elevated app can reject a request. Notification display remains subject to Windows app settings and Do Not Disturb. The Google connection backend is unchanged and is not retested with a live account for this release.

Windows API references: [ShowWindowAsync](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-showwindowasync), [GetForegroundWindow](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-getforegroundwindow).
