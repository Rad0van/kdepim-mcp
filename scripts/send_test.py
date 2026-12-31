# SPDX-License-Identifier: LGPL-3.0-or-later
"""Send one test mail through mail_send and watch it leave.

Sender identity and recipient come from the environment so that no address
is written into this file:

    KDEPIM_TEST_FROM=<identity address> KDEPIM_TEST_TO=<recipient> \
        uv run --project . python scripts/send_test.py
"""

import os
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "src"))
import server as s  # noqa: E402

sender = os.environ.get("KDEPIM_TEST_FROM")
recipient = os.environ.get("KDEPIM_TEST_TO")
if not sender or not recipient:
    sys.exit("set KDEPIM_TEST_FROM and KDEPIM_TEST_TO")

ident = s.pick_identity(sender)
cols = s.collections()
outbox = next(c["id"] for c in cols.values() if c.get("special") == "outbox")

res = s.mail_send(
    to=[recipient],
    subject="Akonadi outbox test",
    body="Test message queued through mail_send into the Akonadi outbox.",
    identity=sender,
)
mid = res["message_id"]
print("queued:", {k: res[k] for k in ("from", "to", "subject")})

ok = False
for n in range(18):
    time.sleep(5)
    waiting = s.ak("items", collection=outbox, payload="envelope")
    mine = [i for i in waiting if i.get("message_id") and i["message_id"] in mid]
    in_sent = []
    if ident["sent_folder_id"]:
        in_sent = [
            i for i in s.ak("items", collection=ident["sent_folder_id"], limit=10, payload="envelope")
            if i.get("message_id") and i["message_id"] in mid
        ]
    print(f"{(n + 1) * 5:3d}s  in outbox: {[(i['id'], i['flags']) for i in mine]}  in sent folder: {[i['id'] for i in in_sent]}")
    if in_sent and not mine:
        ok = True
        break

print("RESULT:", "sent, copy filed in " + cols[ident["sent_folder_id"]]["path"] if ok
      else "NOT confirmed within 90 s; the message may still be in the outbox")
