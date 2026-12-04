# FocusDesk 0.3.1 — event and task scheduling fixes

The previous event dialog removed calendars without write permission from the dropdown. A view-only Google connection could therefore show an empty calendar selector and no useful way to continue. The task scheduling button used the same permission test and disabled itself before the user could choose a calendar or grant access.

## Events

Open Calendar → + New event, or click a free time slot. **Save event in** now lists the calendars returned by Google, including those that need additional permission. A calendar is simply the place where the event appears in Google Calendar, such as Personal or Work.

Choose your calendar. If FocusDesk can only read it, click **Allow saving to this calendar** and approve Google access in your browser. Your title, start time, duration and selected calendar stay in the editor. Google permissions are still required; the app cannot bypass them.

Calendars shared as read-only remain unavailable for writing, and the editor says so. This release saves to calendars you own or the app-created FocusDesk calendar, as allowed by the existing permission model. If the calendar list did not load, use **Refresh calendars** directly in the editor.

Saving remembers the chosen calendar and turns on its visibility in the week view, so a successfully created event is not hidden just because that calendar was previously unchecked. The week view follows the event's date.

## Tasks

Select a task and click **Schedule selected task**. The button now opens the scheduling editor even if extra Calendar write access is needed; that access can be approved inside the editor.

When creating or editing a task, check **Schedule time for this task on my calendar**. Choose the start time, duration and calendar, then click **Save task and schedule**. The editor scrolls when needed and keeps Save/Cancel visible at the bottom.

The task is saved in Google Tasks first, then a Calendar booking is queued using the saved task ID. Retrying a failed booking uses the same event ID and does not create another Google Task. If the task was saved but the booking could not be queued, the editor keeps that saved task and offers **Schedule saved task**. Uncheck scheduling and choose **Done (task saved)** if you only want to keep the task.

Google's Tasks API stores dates, not task times. A timed reservation therefore appears as an ordinary Calendar event linked to the task, while the task remains in Google Tasks. [Google Tasks API reference](https://developers.google.com/workspace/tasks/reference/rest/v1/tasks).

## Updating

Quit the previous app through its tray menu. Open the executable in `FocusDesk-0.3.1`. When it sits beside `FocusDesk-0.3` or `FocusDesk-0.2`, it reuses that earlier data folder and its saved connection. The older executables and data folders are not replaced. If needed, use `--data-dir` to specify the existing folder explicitly.

The five automated suites now include connected-editor regressions using synthetic credentials/API replies: calendar choice with read-only access, the permission action, choosing a destination and verifying its API request, opening task scheduling without Calendar write permission, saving a task plus its timed booking, and retrying a booking without creating a duplicate task. A live Google write still requires your approval and account permissions. The existing sandbox restriction on the native credential-store round-trip test remains documented.
