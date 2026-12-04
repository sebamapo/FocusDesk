# Connect FocusDesk to Google Calendar

**Version 0.3:** connection controls now live under **Calendar → Connections**. Existing connected users should use [Calendar and Tasks](CALENDAR-AND-TASKS.md) to add Tasks and optional calendar editing; a new JSON import is not needed.

FocusDesk implements the connection, but it does not ship with a developer-owned Google OAuth client. For personal use, configure your own Google Cloud Desktop OAuth client once. Do not paste tokens or passwords into chat.

## One-time Google Cloud setup

1. Open [Google Cloud Console](https://console.cloud.google.com/) and select or create a project for FocusDesk.
2. Open **APIs & Services → Library**, find **Google Calendar API**, and enable it for that project.
3. Open **Google Auth Platform**. Configure the app name (for example, FocusDesk), user support email, and developer contact details.
4. Choose the appropriate audience. For a personal Gmail account, use **External** and keep the app in **Testing** initially. Add the Google account you intend to connect under **Audience → Test users**. Workspace administrators can impose additional restrictions.
5. In **Data Access**, configure the permissions that this app requests:
   - `https://www.googleapis.com/auth/calendar.calendarlist.readonly`
   - `https://www.googleapis.com/auth/calendar.events.readonly`
   - `https://www.googleapis.com/auth/calendar.app.created` if scheduling is wanted.
6. Open **Clients → Create client → Desktop app**. Name it FocusDesk Desktop. Download the client's JSON file. Do not choose Web application or Service account. The app uses the supported desktop loopback flow, not a manually hosted website callback.

Google may update console labels. The authoritative references are [desktop OAuth](https://developers.google.com/identity/protocols/oauth2/native-app) and [Calendar scopes](https://developers.google.com/workspace/calendar/api/auth).

## Connect in the application

1. Open **FocusDesk.exe → Calendar → Connections**.
2. Click **Import Desktop OAuth JSON**, and select the downloaded JSON file. The client configuration is saved in Windows Credential Manager; its original file is not copied into the activity database or calendar cache.
3. If you want to schedule blocks, check **Request permission to schedule on an app-created FocusDesk calendar**.
4. Click **Connect Google**. Complete account selection and consent in your system browser. Return to FocusDesk to check the connection status. The app never receives your Google password.
5. Check the calendars you want to display and click **Refresh**. The weekly grid shows the selected week in local time, including recurring instances and all-day events.
6. For scheduling, click **Create FocusDesk calendar** once. This creates a separate secondary calendar; it does not edit your existing calendars.
7. Close Connections, click **+ New event** or a free grid slot, enter a title/start/duration, choose a calendar, then click **Schedule block**. These are ordinary calendar events. They do not increase your tracked focus work and do not automatically start a focus timer.

If you connected for viewing only, check the scheduling permission and use **Reconnect / permissions**, then grant the additional permission.

## What is saved and synchronized

- Access tokens are held in memory. Refresh tokens and the imported desktop client configuration are saved in Windows Credential Manager under an installation-specific FocusDesk entry.
- Calendar selection/account metadata is saved in `preferences.ini`. Event display fields and unsent focus blocks are saved in `calendar-cache.json` beside the local database. Calendar cache is not encrypted.
- The app reads only selected calendars for its agenda, although Google's OAuth read permissions cover the account's accessible calendars.
- The selected calendar week is refreshed every five minutes. This release performs bounded agenda refreshes; it does not yet implement sync-token incremental synchronization or webhooks.
- After your account and dedicated calendar have been confirmed, requested focus blocks are written to a durable local queue before they are sent. Temporary failures preserve the queue. Automatic retries are capped and use backoff; **Retry pending blocks** retries the same event IDs.
- Duplicate-ID responses are verified against app ownership metadata. Existing unrelated events are never overwritten. Calendar changes are read on refresh; version 0.3 also supports explicit event edits/deletes on writable calendars, protected by etag checks.
- A calendar creation has no client-selected ID. If its response is lost, the app refuses to create another automatically. Check Google Calendar before using **Resolve an uncertain calendar creation**.
- **Disconnect** cancels requests, removes local credentials/cache/unsent blocks, and attempts Google token revocation. Remote calendars and already-created events remain. If revocation cannot be confirmed, remove access in your [Google Account connections](https://myaccount.google.com/connections).
- Deleting activity/session history in Settings does not disconnect Google. Use Calendar → Disconnect to remove Calendar data.

## Common setup errors

| Symptom | What to check |
|---|---|
| Access blocked / app not available to this user | Add the same account as a test user; verify the project's audience; check Workspace administrator policy |
| Calendar requests denied | Enable Google Calendar API in the OAuth client's project; verify granted scopes |
| Invalid client or redirect issue | Import a Desktop app JSON; the app uses a local `127.0.0.1` callback with a temporary port |
| Calendar view works but scheduling is disabled | Reconnect with scheduling enabled, then create the dedicated FocusDesk calendar |
| Connection expires during testing | External apps in Testing that request Calendar scopes generally have seven-day refresh tokens; reconnect when needed |
| Secure credential storage fails | Check Windows Credential Manager availability; the app does not fall back to plaintext token storage |
| Pending blocks remain | Check connection status; retry. A permanent permission error needs corrected access or reconnect before retrying |

Refresh-token testing behavior: [Google OAuth documentation](https://developers.google.com/identity/protocols/oauth2). Before distributing the app publicly, check [Google's sensitive-scope verification requirements and exceptions](https://developers.google.com/identity/protocols/oauth2/production-readiness/sensitive-scope-verification); personal testing does not imply a publicly verified app.

## Verification limits

The implementation is checked with synthetic OAuth/token/API replies, including a real local TCP callback. The native Windows Credential Manager round-trip test is included but is skipped when this execution sandbox denies writes (Windows error 5); run it in a normal Windows user session to validate the native vault. Secure-storage success/failure behavior is separately tested with an injected synthetic store. These checks do not authorize a real Google account. A live end-to-end Calendar check requires your configured OAuth client and your browser consent. Until that is completed, do not describe a real account as connected or a real Google event as successfully created.
