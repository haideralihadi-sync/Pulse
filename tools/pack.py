"""Build offline pages with embedded binaries and no third-party resources."""
from base64 import b64encode
from pathlib import Path
import sys
from pocket import pack_reference

root = Path(__file__).resolve().parents[1]


def read(path):
    return (root / path).read_text(encoding="utf-8")


def embedded(path):
    return b64encode((root / path).read_bytes()).decode("ascii")


chat = read("web/chat.html").split('<!--CHAT-->')[1]
css = read("web/chat.css") + "\n" + read("web/sense.css")
script = "\n".join(read("web/"+f+".js") for f in ("language","research","learn","archive","sync","learn-ui","tools","route","sense","chat"))
script = script.replace("__CHAT_WASM__", embedded("build/chat.wasm"))
script = script.replace("__LANGUAGE__", embedded("models/Pulse-Language.bin"))
script = script.replace("__SENSE_WASM__", embedded("build/sense.wasm")).replace("__ROUTE__", embedded("models/Route.bin"))
page = read("web/index.html").replace("<title>Pulse · Learning studio", "<title>Pulse · Offline chat")
header = page.split("<body>")[0]
standalone = header.replace("/*STYLE*/", css) + "<body>" + chat + "<script>" + script + "</script></body></html>"
(root / "dist/Pulse-Chat.html").write_text(standalone, encoding="utf-8")
if "--mini" in sys.argv:
    raise SystemExit(0)
pocket,notes=pack_reference()
answers=read('web/answers.js').replace('__ANSWERS__',notes)
mini=standalone.replace('<script>', '<script>'+answers.replace('__POCKET__',pocket)+'\n',1)
(root / "dist/Pulse-Pocket.html").write_text(mini,encoding="utf-8")
script=answers.replace('__POCKET__','')+'\n'+script

studio = read("web/app.js").replace("__DIGITS__", embedded("web/digits.bin")).replace("__WASM__", embedded("build/pulse.wasm"))
study = read('web/study.js').replace('__QURAN__',embedded('build/study.gz'))
page = page.replace("/*STYLE*/", read("web/style.css") + "\n" + css + "\n" + read('web/study.css'))
page = page.replace('<body>', '<body>\n' + chat + read('web/study.html') + '<div id="studioPage" hidden>')
page = page.replace('<span class="subtitle">Learning studio</span>', '<button id="backToChat" class="subtle">Chat</button>')
page = page.replace('<script>/*SCRIPT*/</script>', '</div>\n<script>' + studio + '\n' + study + '\n' + script + '</script>')
(root / "dist/Pulse.html").write_text(page, encoding="utf-8")
