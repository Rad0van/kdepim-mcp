# kdepim-mcp

MCP server for local KDE PIM data: KMail mail, KOrganizer calendars and to-dos, KAddressBook contacts.

Two parts:

- `helper/` — `akpim`, a small C++ command-line bridge to Akonadi (JSON request on stdin, JSON result on stdout). All reads and writes go through the Akonadi client library, so KMail/KOrganizer see every change and the IMAP/Google resources sync it. Nothing touches Akonadi's database directly.
- `src/server.py` — the MCP server (Python, `uv`), which wraps `akpim` and does the MIME / iCalendar / vCard work.

## Tools

| area | tools |
|---|---|
| mail (read) | `mail_folders`, `mail_list`, `mail_search` (KMail's full-text index), `mail_read`, `mail_save_attachment`, `mail_identities` |
| mail (write) | `mail_set_flags`, `mail_move`, `mail_trash`, `mail_compose` (opens a KMail composer for review), `mail_send` (sends immediately through the outbox) |
| calendar | `calendar_list`, `calendar_events` (recurrences expanded), `calendar_item_get`, `calendar_event_create`, `calendar_event_update`, `calendar_item_delete` |
| to-dos | `todo_list`, `todo_create`, `todo_update` |
| contacts | `contacts_search` |
| other | `pim_sync` |

`KDEPIM_MCP_MODE` limits what the server may do: `full` (default), `nosend` (everything except `mail_send`), `readonly`.

Not supported: attendees/invitations on events, HTML mail bodies when sending, editing a single occurrence of a recurring event, contact writes.

## Build

The helper needs the Akonadi development headers. Either install them system-wide:

    sudo apt install libakonadi-dev libakonadimime-dev libkmime-dev libakonadisearch-dev

or, as done on this machine, unpack the `-dev` packages into a user prefix (`~/.local/opt/kdepim-dev/root`, with the `.so` links pointed at the system runtime libraries) and pass it as `CMAKE_PREFIX_PATH`:

    cmake -S helper -B helper/build -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=$HOME/.local/opt/kdepim-dev/root/usr
    cmake --build helper/build -j

The headers must match the installed KDE PIM release; after a KDE PIM upgrade, refresh them and rebuild.

    uv sync

## Register

    claude mcp add --scope user kdepim -- uv run --project ~/Programming/kdepim-mcp python ~/Programming/kdepim-mcp/src/server.py

## Licence

GNU Lesser General Public License, version 3 or (at your option) any later version. The LGPL text is in `LICENSE`; it supplements the GNU GPL version 3, which is in `COPYING`.
