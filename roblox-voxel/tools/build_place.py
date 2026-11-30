"""Builds Blockhaven.rbxlx (a Roblox Studio place file) from src/ without Rojo.

Usage:  python3 tools/build_place.py [output.rbxlx]

Layout produced (same as default.project.json):
  ReplicatedStorage/Shared/*          <- src/shared   (ModuleScripts)
  ServerScriptService/Server/*        <- src/server   (Main = Script, rest ModuleScripts)
  StarterPlayer/StarterPlayerScripts/Client/*  <- src/client (Controller = LocalScript)
"""
import sys
from pathlib import Path
from xml.sax.saxutils import escape

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "src"

counter = 0


def ref():
    global counter
    counter += 1
    return f"RBX{counter:08X}"


def cdata(text):
    return "<![CDATA[" + text.replace("]]>", "]]]]><![CDATA[>") + "]]>"


def item(cls, name, children="", extra=""):
    return (
        f'<Item class="{cls}" referent="{ref()}"><Properties>'
        f'<string name="Name">{escape(name)}</string>{extra}</Properties>{children}</Item>'
    )


def script_item(path):
    name = path.name
    if name.endswith(".server.luau"):
        cls, name = "Script", name[: -len(".server.luau")]
    elif name.endswith(".client.luau"):
        cls, name = "LocalScript", name[: -len(".client.luau")]
    else:
        cls, name = "ModuleScript", name[: -len(".luau")]
    source = path.read_text(encoding="utf-8")
    return item(cls, name, extra=f'<ProtectedString name="Source">{cdata(source)}</ProtectedString>')


def folder(name, directory):
    kids = "".join(script_item(p) for p in sorted(directory.glob("*.luau")))
    return item("Folder", name, kids)


def build(out):
    parts = [
        '<roblox xmlns:xmime="http://www.w3.org/2005/05/xmlmime" '
        'xmlns:xsi="http://www.w3.org/2001/XMLSchema-instance" '
        'xsi:noNamespaceSchemaLocation="http://www.roblox.com/roblox.xsd" version="4">',
        item("Workspace", "Workspace"),
        item("Lighting", "Lighting"),
        item("Players", "Players"),
        item("ReplicatedStorage", "ReplicatedStorage", folder("Shared", SRC / "shared")),
        item("ServerScriptService", "ServerScriptService", folder("Server", SRC / "server")),
        item("StarterPlayer", "StarterPlayer",
             item("StarterPlayerScripts", "StarterPlayerScripts", folder("Client", SRC / "client"))),
        "</roblox>",
    ]
    out.write_text("\n".join(parts), encoding="utf-8")
    print(f"wrote {out}")


if __name__ == "__main__":
    build(Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "Blockhaven.rbxlx")
