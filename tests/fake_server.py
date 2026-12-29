"""Mail server for the user interface test: IMAP and SMTP with TLS and STARTTLS on localhost.

Usage: python fake_server.py <certificate.pem> <key.pem> [folder with language models]
"""
import base64, hashlib, json, os, re, socket, ssl, sys, threading, time, urllib.parse

USER, PASSWORD = "test@example.com", 'pass "wörd'
# Access token that the sign-in service gives after a renewal; the first one expires at once
ACCESS = "access+2/=="
context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
context.load_cert_chain(sys.argv[1], sys.argv[2])
lock = threading.RLock()

PIXEL = "iVBORw0KGgoAAAANSUhEUgAAAFAAAABQCAIAAAABc2X6AAABEElEQVR4nO3PAUYYAABA0U6SJMlkkszMZDKTSWaSyczMZGYyM8nMJMk3SZKZJMkkk0kySdf599g95r8bvIFBHMJhHMFRHMM7OI53cQIncQrv4X18gA9xGh/hDD7GJziLT3EO5/EZPscFXMQXuIQv8RW+xjf4FpfxHb7HD7iCH/ETfsZVXMMv+BW/4Tpu4CZuIfgdt3EHd3EP9/EH/sQDPMQjPMYT/IWneIa/8Rz/4AVe4hX+xWu8wVscKFy4cOHChQsXLly4cOHChQsXLly4cOHChQsXLly4cOHChQsXLly4cOHChQsXLly4cOHChQsXLly4cOHChQsXLly4cOHChQsXLly4cOHChQsXLvw/hf8BxNxMs+xaJQYAAAAASUVORK5CYII="
HTML = f"""<html><head><style>@import url(https://evil.example/x.css);</style></head><body bgcolor="#eeeeee">
<div style="display:none">hidden preheader</div>
<table width="560" align="center" bgcolor="#ffffff" cellpadding="16"><tr><td>
<h1 style="color:#0b63b5">Breeze Weekly</h1><p>Hello <b>Žiga</b>, here are the news &amp; updates.</p>
<img src="cid:logo" width="80" height="80" alt="Logo"> <img src="https://pictures.example/hero.jpg" width="500" alt="Hero picture">
<p><a href="http://www.example.com/read?utm_source=mail&id=7">Read more</a></p>
<ul><li>First</li><li>Second</li></ul><img src="https://open.example/p.gif" width="1" height="1"><script>alert(1)</script>
</td></tr></table></body></html>"""


def mail(number):
    head = f"From: Sender {number} <sender{number}@example.org>\r\nTo: Test <test@example.com>\r\nDate: Wed, 23 Dec 2026 {number % 24:02}:15:00 +0100\r\nMessage-ID: <m{number}@example.org>\r\n"
    return (head + f"Subject: Mail {number}\r\n\r\nText of mail {number}\r\n").encode()


newsletter = ("From: =?utf-8?Q?Breeze_=E2=80=93_Novice?= <news@example.org>\r\nTo: test@example.com\r\nSubject: Newsletter\r\n"
              "Date: Thu, 24 Dec 2026 08:00:00 GMT\r\nContent-Type: multipart/mixed; boundary=b\r\n\r\n"
              "--b\r\nContent-Type: text/html; charset=utf-8\r\n\r\n" + HTML + "\r\n"
              "--b\r\nContent-Type: image/png\r\nContent-ID: <logo>\r\nContent-Transfer-Encoding: base64\r\n\r\n" + PIXEL + "\r\n"
              "--b\r\nContent-Type: application/pdf; name=report.pdf\r\nContent-Transfer-Encoding: base64\r\n\r\nSGVsbG8=\r\n--b--\r\n").encode()
invoice = ("From: \"Novak, Ana\" <ana@example.si>\r\nTo: test@example.com, bor@example.si\r\nSubject: =?iso-8859-2?Q?Ra=E8un?=\r\n"
           "Message-ID: <r1@example.si>\r\nDate: Thu, 24 Dec 2026 09:00:00 +0100\r\nContent-Type: text/plain; charset=utf-8\r\n"
           "Content-Transfer-Encoding: base64\r\n\r\n"
           + base64.b64encode("Živjo,\n\nračun je na https://www.example.si/racun.\n\nAna".encode()).decode() + "\r\n").encode()

folders = {"INBOX": [], "Sent": [], "Trash": [], "Ko&AWE-arka": []}
flags = {"INBOX": "", "Sent": "\\Sent", "Trash": "\\Trash", "Ko&AWE-arka": ""}
uid = 100


def store(folder, raw, marks=()):
    global uid
    uid += 1
    folders[folder].append({"uid": uid, "raw": raw, "flags": set(marks)})


for n in range(1, 61):
    store("INBOX", mail(n), ("\\Seen",) if n < 55 else ())
store("INBOX", newsletter)
store("INBOX", invoice)


def bearer_ok(answer):
    return base64.b64decode(answer).decode() == f"user=test@web.test\x01auth=Bearer {ACCESS}\x01\x01"


def web(line):
    """HTTPS services: sign-in of Microsoft, Claude and ChatGPT."""
    head = b""
    while (row := line.file.readline()) not in (b"\r\n", b""):
        head += row
    if head.startswith(b"POST /common/"):
        sign_in_service(line, head)
    elif head.startswith((b"GET /unsloth/", b"GET /google/", b"GET /cdn/")):
        model_download(line, head)
    elif head:
        ai_service(line, head)


def model_download(line, head):
    """Hugging Face: sends the download on to another address, which knows parts of a file."""
    path = head.split(b" ")[1].decode()
    part = re.search(rb"\r\nrange: bytes=(\d+)-\r\n", head, re.I)
    print("model:", path.split("/")[1], path.split("/")[-1], part and part[1].decode(), flush=True)
    assert b"cookie" not in head.lower() and b"breeze" not in head.lower() and b"referer" not in head.lower(), head
    if not path.startswith("/cdn/"):
        line.send(f"HTTP/1.1 302 Found\r\nLocation: /cdn/{path.split('/')[-1]}\r\nContent-Length: 0\r\nConnection: close\r\n\r\n")
        line.sock.close()
        return
    file = os.path.join(sys.argv[3], os.path.basename(path))
    size, start = os.path.getsize(file), int(part[1]) if part else 0
    line.send(f"HTTP/1.1 {'206 Partial Content' if part else '200 OK'}\r\nContent-Length: {size - start}\r\n"
              + (f"Content-Range: bytes {start}-{size - 1}/{size}\r\n" if part else "") + "Connection: close\r\n\r\n")
    with open(file, "rb") as source:
        source.seek(start)
        while (data := source.read(1 << 20)):
            line.send(data)
    line.sock.close()


def ai_service(line, head):
    """Claude and ChatGPT: check the request strictly and label by subject."""
    method, path, _ = head.split(b"\r\n")[0].decode().split(" ")
    fields = {k.lower(): v for k, v in (r.split(": ", 1) for r in head.decode().split("\r\n")[1:] if r)}
    claude = "x-api-key" in fields
    key = fields["x-api-key"] if claude else fields["authorization"].removeprefix("Bearer ")
    assert "cookie" not in fields and "breeze" not in head.decode().lower(), head
    assert not claude or fields["anthropic-version"] == "2026-10-21", head
    status = "200 OK"
    if key != "test-key":
        status, answer = "401 Unauthorized", {"error": {"type": "authentication_error", "message": "bad key " + key}}
    elif method == "GET":
        assert path.split("?")[0] == "/v1/models", path
        names = ["claude-opus-5-6", "claude-haiku-5-5"] if claude else ["gpt-6.2-sol", "gpt-6-luna", "gpt-audio-mini", "text-embedding-3-small"]
        answer = {"data": [{"id": n} for n in names]}
    else:
        request = json.loads(line.file.read(int(fields["content-length"])))
        text = request["messages"][0]["content"] if claude else request["input"]
        task = request["system"] if claude else request["instructions"]
        writes = task.startswith("You write a mail")
        form = {} if writes else request["output_config"]["format"] if claude else request["text"]["format"]
        assert path == ("/v1/messages" if claude else "/v1/responses") and (writes or form["type"] == "json_schema"), (path, request)
        assert not writes or not re.search(r"\w@\w", text), text
        assert claude or request["store"] is False
        assert "test@example.com" not in text and "bor@example.si" not in text and "report.pdf" not in text, text
        subject = re.search(r"^Subject: (.*)$", text, re.M)[1]
        label = {"Newsletter": "newsletter", "Račun": "receipt", "Mail 58": "archive", "Mail 59": "reply", "Mail 60": "spam"}.get(subject, "message")
        print("AI", "claude" if claude else "openai", request["model"], subject, label, flush=True)
        # A new mail: names the kind of text, with a mark that turns the direction of text
        words = "Draft: " + re.search(r"^Kind of text: ([\w ]+)", task, re.M)[1] + "\u202e\n[name]" if writes else json.dumps({"label": label})
        # The instructions of the user come back too
        notes = re.search(r"^Notes of the user for the new text: (.*)$", text, re.M)
        size = re.search(r"^- Message size: (\w+)", task, re.M)
        assert not writes or size, task
        if writes and size[1] != "small":
            words = words.replace("\u202e", " (" + size[1] + ")\u202e")
        if writes and notes:
            words = words.replace("\u202e", " + " + notes[1] + "\u202e")
        if writes:
            time.sleep(1)
        answer = ({"stop_reason": "end_turn", "content": [{"type": "thinking", "thinking": ""}, {"type": "text", "text": words}]} if claude else
                  {"status": "completed", "output": [{"type": "reasoning", "summary": []},
                                                     {"type": "message", "content": [{"type": "output_text", "text": words}]}]})
    body = json.dumps(answer)
    line.send(f"HTTP/1.1 {status}\r\nContent-Type: application/json\r\nContent-Length: {len(body)}\r\nConnection: close\r\n\r\n{body}")
    line.sock.close()


def sign_in_service(line, head):
    """Token endpoint of Microsoft: a code (the PKCE challenge itself), then one renewal, then a refusal."""
    size = int(re.search(rb"content-length: (\d+)", head, re.I)[1])
    form = dict(urllib.parse.parse_qsl(line.file.read(size).decode(), strict_parsing=True))
    assert head.startswith(b"POST /common/oauth2/v2.0/token ") and form["client_id"] == "test-client", (head, form)
    status = "200 OK"
    if form["grant_type"] == "authorization_code":
        challenge = base64.urlsafe_b64encode(hashlib.sha256(form["code_verifier"].encode()).digest()).decode().rstrip("=")
        assert challenge == form["code"] and re.match(r"http://localhost:\d+$", form["redirect_uri"]), form
        answer = {"access_token": "access-1", "refresh_token": "refresh+1", "expires_in": 60}
    elif form["refresh_token"] == "refresh+1":
        answer = {"access_token": ACCESS, "refresh_token": "refresh+2", "expires_in": 3600}
    else:
        status = "400 Bad Request"
        answer = {"error": "invalid_grant", "error_description": "AADSTS70000: The grant has expired. Trace ID: x"}
    print("sign-in service:", form["grant_type"], status, flush=True)
    body = json.dumps(answer)
    line.send(f"HTTP/1.1 {status}\r\nContent-Type: application/json\r\nContent-Length: {len(body)}\r\nConnection: close\r\n\r\n{body}")
    line.sock.close()


class Line:
    def __init__(self, sock, tls):
        self.sock = context.wrap_socket(sock, server_side=True) if tls else sock
        self.file = self.sock.makefile("rb")

    def start_tls(self):
        self.__init__(self.sock, True)

    def send(self, data):
        self.sock.sendall(data if isinstance(data, bytes) else data.encode())


def imap(line):
    secure = isinstance(line.sock, ssl.SSLSocket)
    line.send("* OK ready\r\n")
    selected = None
    signed = False
    known = 0
    while True:
        raw = line.file.readline()
        if not raw:
            return
        while (m := re.search(rb"\{(\d+)\}\r\n$", raw)):
            line.send("+ go on\r\n")
            raw = raw[:m.start()] + b'"' + line.file.read(int(m[1])).replace(b"\\", b"\\\\").replace(b'"', b'\\"') + b'"' + line.file.readline()
        text = raw.rstrip(b"\r\n").decode("utf-8", "surrogateescape")
        tag, command, *rest = text.split(" ", 2)
        rest = rest[0] if rest else ""
        by_uid = command == "UID"
        if by_uid:
            command, rest = rest.split(" ", 1)
        ok = lambda message="done": line.send(f"{tag} OK {message}\r\n")
        no = lambda message: line.send(f"{tag} NO {message}\r\n")
        box = folders.get(selected, [])
        with lock:
            # Like real servers, tells about mails that arrived since the last command
            if selected and command != "SELECT" and len(box) > known:
                line.send(f"* {len(box)} EXISTS\r\n")
            known = len(box)
            if command == "STARTTLS":
                ok()
                line.start_tls()
                secure = True
            elif command == "CAPABILITY":
                line.send("* CAPABILITY IMAP4rev1 " + ("AUTH=PLAIN AUTH=XOAUTH2 UIDPLUS MOVE NAMESPACE" if secure else "STARTTLS LOGINDISABLED") + "\r\n")
                ok()
            elif command == "AUTHENTICATE" and secure and rest == "XOAUTH2":
                line.send("+ \r\n")
                signed = bearer_ok(line.file.readline())
                if not signed:
                    line.send("+ eyJzdGF0dXMiOiI0MDEifQ==\r\n")
                    assert line.file.readline() == b"\r\n"
                ok() if signed else no("AUTHENTICATE failed.")
            elif command == "AUTHENTICATE" and secure:
                line.send("+ \r\n")
                _, user, password = base64.b64decode(line.file.readline()).decode().split("\0")
                signed = user == USER and password == PASSWORD
                ok() if signed else no("[AUTHENTICATIONFAILED] Invalid password")
            elif not signed:
                no("not signed in")
            elif command == "LIST":
                for name, mark in flags.items():
                    line.send(f'* LIST ({mark}) "/" "{name}"\r\n')
                ok()
            elif command == "NAMESPACE":
                line.send('* NAMESPACE (("" "/")) NIL NIL\r\n')
                ok()
            elif command in ("CREATE", "RENAME", "DELETE", "SUBSCRIBE", "UNSUBSCRIBE"):
                names = re.findall(r'"([^"]*)"', rest)
                print(command, *names, flush=True)
                if command in ("RENAME", "DELETE"):
                    assert selected is None or not (selected + "/").startswith(names[0] + "/"), "changes the selected folder"
                if command == "CREATE" and (names[0] in folders or "refused" in names[0]):
                    no("[CANNOT] The server refuses this name")
                    continue
                if command == "CREATE":
                    folders[names[0]], flags[names[0]] = [], ""
                elif command == "DELETE":
                    del folders[names[0]], flags[names[0]]
                elif command == "RENAME":
                    for old in [n for n in folders if (n + "/").startswith(names[0] + "/")]:
                        folders[names[1] + old[len(names[0]):]] = folders.pop(old)
                        flags[names[1] + old[len(names[0]):]] = flags.pop(old)
                ok()
            elif command in ("STATUS", "SELECT") and re.match(r'"((?:[^"\\]|\\.)*)"', rest)[1] not in folders:
                print("MISSING", command, rest, flush=True)
                if command == "SELECT":
                    selected = None
                no("[NONEXISTENT] No such folder")
            elif command == "STATUS":
                name = re.match(r'"((?:[^"\\]|\\.)*)"', rest)[1]
                unseen = sum("\\Seen" not in m["flags"] for m in folders[name])
                line.send(f'* STATUS "{name}" (UNSEEN {unseen} UIDNEXT {uid + 1})\r\n')
                ok()
            elif command == "SELECT":
                selected = rest.strip('"')
                known = len(folders[selected])
                line.send(f"* {len(folders[selected])} EXISTS\r\n* OK [UIDNEXT {uid + 1}] next\r\n")
                ok("[READ-WRITE] done")
            elif command == "FETCH":
                wanted, items = rest.split(" ", 1)
                for number, m in enumerate(box, 1):
                    value = m["uid"] if by_uid else number
                    if not any(int(p.split(":")[0]) <= value <= int(p.split(":")[-1]) for p in wanted.split(",")):
                        continue
                    raw_mail = m["raw"]
                    if "HEADER" in items:
                        part, name = raw_mail.split(b"\r\n\r\n")[0] + b"\r\n\r\n", "BODY[HEADER.FIELDS (FROM TO SUBJECT DATE CONTENT-TYPE)]"
                    else:
                        part, name = raw_mail, "BODY[]"
                        if (cut := re.search(r"BODY\.PEEK\[\]<0\.(\d+)>", items)):
                            part, name = raw_mail[:int(cut[1])], "BODY[]<0>"
                    line.send(f'* {number} FETCH (UID {m["uid"]} FLAGS ({" ".join(m["flags"])}) RFC822.SIZE {len(raw_mail)} INTERNALDATE "24-Dec-2026 09:00:00 +0100" {name} {{{len(part)}}}\r\n'.encode() + part + b")\r\n")
                ok()
            elif command == "SEARCH":
                if "UNSEEN" in rest:
                    found = [m["uid"] for m in box if "\\Seen" not in m["flags"]]
                else:
                    word = re.search(r'TEXT "(.*)"', rest)[1].lower()
                    assert word == "račun", word
                    found = [m["uid"] for m in box if m["raw"] == invoice]
                line.send("* SEARCH " + " ".join(map(str, found)) + "\r\n")
                ok()
            elif command == "STORE":
                number, mode, marks = rest.split(" ", 2)
                for m in box:
                    if m["uid"] in map(int, number.split(",")):
                        (m["flags"].update if mode[0] == "+" else m["flags"].difference_update)(marks.strip("()").split())
                ok()
            elif command == "MOVE":
                number, target = rest.split(" ", 1)
                print("MOVE", number.count(",") + 1, "to", target, flush=True)
                for m in [m for m in box if m["uid"] in map(int, number.split(","))]:
                    store(target.strip('"'), m["raw"], m["flags"])
                    line.send(f"* {box.index(m) + 1} EXPUNGE\r\n")
                    box.remove(m)
                ok()
            elif command == "EXPUNGE":
                print("EXPUNGE", rest.count(",") + 1, flush=True)
                for m in [m for m in box if m["uid"] in map(int, rest.split(",")) and "\\Deleted" in m["flags"]]:
                    line.send(f"* {box.index(m) + 1} EXPUNGE\r\n")
                    box.remove(m)
                ok()
            elif command == "APPEND":
                m = re.match(r'"([^"]*)" \(\\Seen\) "(.*)"$', rest, re.S)
                store(m[1], re.sub(r"\\(.)", r"\1", m[2]).encode("utf-8", "surrogateescape"), ("\\Seen",))
                ok()
            elif command == "LOGOUT":
                line.send("* BYE\r\n")
                return
            else:
                line.send(f"{tag} BAD {command}\r\n")


def smtp(line):
    secure = isinstance(line.sock, ssl.SSLSocket)
    line.send("220 ready\r\n")
    while (raw := line.file.readline()):
        text = raw.decode().strip()
        upper = text.upper()
        if upper.startswith("EHLO"):
            assert text == "EHLO [127.0.0.1]"
            line.send("250-localhost\r\n250 " + ("AUTH LOGIN PLAIN XOAUTH2" if secure else "STARTTLS") + "\r\n")
        elif upper == "STARTTLS":
            line.send("220 go\r\n")
            line.start_tls()
            secure = True
        elif upper.startswith("AUTH PLAIN") and secure:
            _, user, password = base64.b64decode(text.split()[2]).decode().split("\0")
            line.send("235 ok\r\n" if (user, password) == (USER, PASSWORD) else "535 wrong\r\n")
        elif upper.startswith("AUTH XOAUTH2") and secure:
            if bearer_ok(text.split()[2]):
                line.send("235 ok\r\n")
            else:
                line.send("334 eyJzdGF0dXMiOiI0MDEifQ==\r\n")
                assert line.file.readline() == b"\r\n"
                line.send("535 5.7.3 Authentication unsuccessful\r\n")
        elif upper.startswith("RCPT") and "refused@" in text:
            line.send("550 refused\r\n")
        elif upper == "DATA":
            line.send("354 go\r\n")
            data = b""
            while (row := line.file.readline()) != b".\r\n":
                data += row
            print("SMTP mail:\n" + data.decode(), flush=True)
            # Mail to oneself arrives in the inbox
            if b"To: test@example.com" in data:
                with lock:
                    store("INBOX", data)
            line.send("250 ok\r\n")
        elif upper == "QUIT":
            line.send("221 bye\r\n")
            return
        else:
            line.send("250 ok\r\n")


def serve(port, handler, tls):
    server = socket.create_server(("127.0.0.1", port))
    def client(sock):
        try:
            handler(Line(sock, tls))
        except (OSError, ssl.SSLError):
            pass
    while True:
        sock, _ = server.accept()
        threading.Thread(target=client, args=(sock,), daemon=True).start()


for arguments in ((21993, imap, True), (21143, imap, False), (21465, smtp, True), (21587, smtp, False), (21443, web, True)):
    threading.Thread(target=serve, args=arguments, daemon=True).start()
print("ready", flush=True)
threading.Event().wait()
