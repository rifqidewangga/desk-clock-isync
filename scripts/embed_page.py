# Runs before every build. Writes two headers into the build folder:
#   web_page.h    web/index.html, compressed (the ESP8266 sends it as it is, the browser unpacks it)
#   build_info.h  a number that is different for every version of the source code
import gzip
import hashlib
from pathlib import Path

Import("env")  # noqa: F821

project = Path(env.subst("$PROJECT_DIR"))  # noqa: F821
output = Path(env.subst("$BUILD_DIR")) / "generated"  # noqa: F821


def write_if_changed(path, text):
    if not path.exists() or path.read_text() != text:
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text)


page = gzip.compress((project / "web/index.html").read_bytes(), 9, mtime=0)
write_if_changed(
    output / "web_page.h",
    "#pragma once\n#include <pgmspace.h>\n"
    f"static const unsigned char kWebPage[{len(page)}] PROGMEM = {{{','.join(map(str, page))}}};\n",
)

sources = [path for folder in ("include", "lib", "scripts", "src", "web") for path in (project / folder).rglob("*") if path.is_file()]
digest = hashlib.sha256()
for path in sorted(sources) + [project / "platformio.ini"]:
    digest.update(str(path.relative_to(project)).encode() + b"\0" + path.read_bytes() + b"\0")
write_if_changed(output / "build_info.h", f'#pragma once\n#define FW_BUILD "{digest.hexdigest()[:12]}"\n')

env.Append(CPPPATH=[str(output)])  # noqa: F821
