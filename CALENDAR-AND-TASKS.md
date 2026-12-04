# FocusDesk 0.3.1 — weekly Calendar and Google Tasks

See [the 0.3.1 scheduling fixes](FIXES-0.3.1.md). The event/task editors now explain calendar choice and can request missing write access without losing the draft.

## Keep your existing connection

Quit the old version through its tray menu before starting 0.3.1. When `FocusDesk-0.3.1` sits beside `FocusDesk-0.3` or `FocusDesk-0.2`, the new app automatically reuses the earlier `data` folder, including its Google credential-store reference, activity history, calendar selection and cache. It does not copy, remove or replace that folder. The single-instance data lock prevents both versions from using it at once.

If you moved the app elsewhere, use `FocusDesk.exe --data-dir "path-to-your-existing-data-folder"`. The new version's Settings screen shows the actual data folder. A new folder without a sibling previous installation starts fresh.

## Enable Tasks and calendar editing

Your working Calendar connection can stay configured. You do not need a new OAuth client or a new JSON import.

1. In the **same Google Cloud project** used by your existing Desktop OAuth client, enable **Google Tasks API**. Keep Google Calendar API enabled.
2. In Google Auth Platform → Data Access, add `https://www.googleapis.com/auth/tasks` for task management. For editing existing events, also configure `https://www.googleapis.com/auth/calendar.events.owned`.
3. Open **Calendar → Connections** in FocusDesk.
4. Check **Allow Google Tasks**. Check **Allow creating, editing and deleting events in calendars you own** if wanted. Keep the dedicated FocusDesk calendar option checked if you already use it.
5. Click **Reconnect / permissions** and complete Google's consent screen. If your Cloud app is in Testing, use an account listed as a test user.
6. Close Connections. The calendar and task lists refresh. Choose the task list in the right panel.

Tasks permission covers task management, including explicit deletion. Calendar editing permission covers calendars you own; shared calendars without ownership remain viewable and can be opened in Google Calendar for editing. Denying the extra permissions leaves the existing Calendar reading features available.

New users can follow [the initial OAuth setup guide](GOOGLE-CALENDAR-SETUP.md), using the **Connections** dialog for import and consent.

## Weekly view

- Monday–Sunday columns, local-time hour grid, highlighted today, current-time line, colored calendar events, and separate columns for overlapping appointments.
- Previous/next week and Today navigate real API date ranges, including the full displayed days. Events are refreshed every five minutes and can also be refreshed in Connections.
- All-day events and dated, incomplete tasks appear in the date lane. The lane shows up to two chips per day plus an overflow count; every task remains available in the task panel. Multi-day timed events split across day columns.
- Click a free slot or drag a time range to create an event. Choose a writable target calendar. With only the dedicated-calendar permission, create/use the FocusDesk calendar in Connections.
- Click an event to view or edit it. Drag a writable same-day timed event to move it; drag its bottom edge to resize. Changes snap to 15-minute boundaries. Calendar edits/deletes use the last fetched etag to detect a conflicting Google change; refresh if a conflict is reported.
- All-day events are displayed and can be opened in Google Calendar. This release does not edit them inside the app. Timed multi-day events can be edited through their details, while grid dragging is limited to same-day events.
- Basic title/start/end editing is supported. Full invitation/RSVP workflows, recurrence rule editing, meeting creation, and resource booking remain in Google Calendar. Expanded recurring occurrences are shown; edits to a displayed occurrence target that occurrence, not an entire series.

## Tasks

- Choose a Google task list, create tasks, edit titles/notes/dates, complete/reopen with the checkbox, show completed items, and explicitly delete tasks.
- Double-click a task or click its date chip to open its editor. Tasks without a date stay in the task panel.
- **Focus on selected task** starts a local 25-minute focus session with the task's title. It does not automatically complete the Google Task.
- **Schedule selected task** creates an ordinary Calendar event containing private links to the task/list IDs. Completing/deleting the task does not delete its Calendar blocks, and deleting a Calendar block does not delete the task.
- Google's public Tasks API exposes a date, not a task's scheduled time or duration. The app preserves the date literally instead of shifting UTC midnight into the previous local day. Timed work is represented by the linked Calendar event; it is not a timed task field in Google's Tasks service.
- Assigned Docs/Chat tasks, task recurrence, and task reminder settings are outside this release. Up to 2000 tasks from the selected list are loaded into the local view; a limit message appears when that cap is reached.

[Google Tasks resource and date limitation](https://developers.google.com/workspace/tasks/reference/rest/v1/tasks), [Tasks permissions](https://developers.google.com/workspace/tasks/auth), [Calendar permissions](https://developers.google.com/workspace/calendar/api/auth).

## Reliability and privacy

Existing app activity stays local. Only explicitly requested Calendar/Tasks operations go to Google. OAuth configuration and refresh tokens remain in Windows Credential Manager; access tokens stay in memory. Calendar/task cache (including task notes) and pending Calendar blocks are stored locally without database encryption.

New Calendar events retain stable IDs in a durable queue and can safely be retried after ambiguous responses. Task creation does not have the same client-ID mechanism: it is never automatically retried after an ambiguous response. Refresh and inspect the task list before creating it again. Other task edits/deletes require connectivity and report unconfirmed results so you can refresh before retrying.

Calendar and Tasks reads use paginated, bounded polling, not push notifications or sync-token incremental synchronization. Dates shown on screen use the computer's local time zone. The hourly grid uses wall-clock rows; repeated daylight-saving hours do not have separate rows.

Disconnect removes local Google credentials, cached Calendar/Tasks data and unsent blocks, and attempts Google token revocation. Remote events/tasks remain. Deleting activity/session history in Settings is separate from disconnecting Google.

## Validation limits

API tests use synthetic Google replies and a real local OAuth callback. They cover Tasks pagination/creation/completion/edit/deletion, date semantics, uncertain-create handling, week boundaries, optional permissions, event ownership, etag conflicts, queue recovery and cancellation. Grid tests cover overlap layout, midnight splitting, slot selection, read-only events and writable-event drag/resize. User interface tests also check week navigation and focus-session controls.

The native Windows Credential Manager test is skipped when this execution sandbox denies writes. The user has confirmed that the earlier Calendar connection works in their Windows session. New Tasks operations and additional Calendar editing still require consent and a live account check in that session.

The preview screenshot uses clearly labeled example data inspired by the supplied reference. It does not insert example appointments or tasks into a real account. `--preview-demo` works only with `--preview`.
