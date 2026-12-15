"""Text from a web page to the radio, through the ELRS TX backpack's Wi-Fi.

The computer joins the backpack's Wi-Fi (or the backpack is on the same home
network). This app sends what you type to the backpack's  POST /text  (the
modified firmware in LabTimeOSD/backpack, branch lap-text); the
backpack passes it to the ELRS module, EdgeTX gets it as trainer inputs and
the Lua widget LabTimeOSD/lua/WIDGETS/TxtTest shows it.

    pip install -r requirements.txt
    python app.py                     ->  http://127.0.0.1:5000
    python app.py --backpack 10.0.0.1 --port 5000
"""
import argparse
import datetime
import urllib.error
import urllib.parse
import urllib.request

from flask import Flask, redirect, render_template_string, request, url_for

MAX_TEXT = 32   # the backpack's limit (printable ASCII; others become '?')

app = Flask(__name__)
state = {"backpack": "10.0.0.1", "history": []}   # history: newest first

PAGE = """<!DOCTYPE html>
<html lang="pl"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Tekst do aparatury</title>
<style>
 body{font-family:sans-serif;max-width:620px;margin:24px auto;padding:0 12px;background:#111;color:#eee}
 input,button{font-size:18px;padding:8px;margin:4px 0;box-sizing:border-box}
 input[name=t]{width:100%} button{width:100%;background:#2a7;color:#fff;border:0;cursor:pointer}
 .ok{color:#5d5}.err{color:#f66}.m{color:#999;font-size:14px} code{color:#fc6}
 table{width:100%;border-collapse:collapse;font-size:15px} td{padding:4px;border-bottom:1px solid #333}
</style></head><body>
<h2>Tekst do aparatury (backpack ELRS)</h2>
<form method="post" action="{{ url_for('send') }}">
  <input name="t" maxlength="{{ max_text }}" placeholder="tekst, do {{ max_text }} znaków" autofocus required>
  <label class="m">Adres backpacka
    <input name="backpack" value="{{ backpack }}" style="width:220px"></label>
  <button>Wyślij</button>
</form>
<p class="m">Polskie litery i inne znaki spoza ASCII backpack zamienia na <code>?</code>.</p>
{% if history %}
<h3>Wysłane</h3>
<table>
{% for h in history %}
 <tr><td class="m">{{ h.time }}</td><td><code>{{ h.text }}</code></td>
     <td class="{{ 'ok' if h.ok else 'err' }}">{{ h.reply }}</td></tr>
{% endfor %}
</table>
{% endif %}
</body></html>"""


def send_to_backpack(host, text):
    """POST /text to the backpack. Returns (ok, reply text)."""
    data = urllib.parse.urlencode({"t": text}).encode()
    req = urllib.request.Request(f"http://{host}/text", data=data, method="POST")
    try:
        with urllib.request.urlopen(req, timeout=4) as r:
            return True, r.read().decode(errors="replace").strip()
    except urllib.error.HTTPError as e:
        body = e.read().decode(errors="replace").strip()
        if e.code == 404 or e.code == 302:
            return False, f"HTTP {e.code}: backpack bez /text (oryginalny firmware?)"
        return False, f"HTTP {e.code}: {body}"
    except (urllib.error.URLError, OSError) as e:
        reason = getattr(e, "reason", e)
        return False, f"brak połączenia z {host}: {reason}"


@app.get("/")
def index():
    return render_template_string(PAGE, backpack=state["backpack"], history=state["history"], max_text=MAX_TEXT)


@app.post("/send")
def send():
    text = request.form.get("t", "").strip()[:MAX_TEXT]
    host = request.form.get("backpack", "").strip() or state["backpack"]
    state["backpack"] = host
    if text:
        ok, reply = send_to_backpack(host, text)
        state["history"].insert(0, {"time": datetime.datetime.now().strftime("%H:%M:%S"),
                                    "text": text, "ok": ok, "reply": reply})
        del state["history"][20:]
    return redirect(url_for("index"))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--backpack", default="10.0.0.1", help="backpack address (default 10.0.0.1)")
    ap.add_argument("--host", default="127.0.0.1", help="0.0.0.0: reachable from other devices too")
    ap.add_argument("--port", type=int, default=5000)
    a = ap.parse_args()
    state["backpack"] = a.backpack
    app.run(host=a.host, port=a.port)


if __name__ == "__main__":
    main()
