"""Independent text reader used to check Cocoa's RTF output."""

from __future__ import annotations

import re

# Destinations whose content is not part of the text of the document.
SKIP = frozenset(
    [
        "fonttbl",
        "colortbl",
        "stylesheet",
        "info",
        "pict",
        "object",
        "objdata",
        "header",
        "headerl",
        "headerr",
        "headerf",
        "footer",
        "footerl",
        "footerr",
        "footerf",
        "fldinst",
        "generator",
        "listtable",
        "listoverridetable",
        "revtbl",
        "rsidtbl",
        "themedata",
        "datastore",
        "colorschememapping",
        "latentstyles",
        "xmlnstbl",
        "filetbl",
        "bkmkstart",
        "bkmkend",
        "panose",
        "falt",
        "pgdsctbl",
        "mmathpr",
        "datafield",
        "template",
        "operator",
        "author",
        "title",
        "subject",
        "keywords",
        "doccomm",
        "company",
        "manager",
        "category",
        "userprops",
        "nextgraphic",
        "nonshppict",
        "shpinst",
        "sp",
        "sn",
        "sv",
        "xe",
        "tc",
        "atnid",
        "atnauthor",
        "annotation",
        "atrfstart",
        "atrfend",
    ]
)

# Control words that stand for a character.
SPECIAL = {
    "par": "\n",
    "line": "\n",
    "sect": "\n",
    "page": "\n",
    "row": "\n",
    "tab": "\t",
    "cell": "\t",
    "emdash": "\u2014",
    "endash": "\u2013",
    "emspace": "\u2003",
    "enspace": "\u2002",
    "qmspace": "\u2005",
    "bullet": "\u2022",
    "lquote": "\u2018",
    "rquote": "\u2019",
    "ldblquote": "\u201c",
    "rdblquote": "\u201d",
}

# The text encoding implied by each font character set.
CHARSET = {
    0: "cp1252",
    1: "cp1252",
    2: "cp1252",
    77: "mac_roman",
    78: "shift_jis",
    79: "euc_kr",
    80: "gb2312",
    81: "big5",
    83: "mac_roman",
    84: "mac_roman",
    128: "cp932",
    129: "cp949",
    130: "johab",
    134: "gbk",
    136: "cp950",
    161: "cp1253",
    162: "cp1254",
    163: "cp1258",
    177: "cp1255",
    178: "cp1256",
    186: "cp1257",
    204: "cp1251",
    222: "cp874",
    238: "cp1250",
    254: "cp437",
    255: "cp850",
}

TOKEN = re.compile(
    r"\\([a-zA-Z]{1,32})(-?\d{1,10})?[ ]?"  # 1,2: control word, parameter
    r"|\\'([0-9a-fA-F]{2})"  # 3: byte in hexadecimal
    r"|\\([^a-zA-Z])"  # 4: control symbol
    r"|([{}])"  # 5: group
    r"|[\r\n]+"  #    ignored
    r"|([\x80-\xff]+)"  # 6: bytes above 127
    r"|(.)",  # 7: literal character
    re.DOTALL,
)


def codec_ok(name: str) -> bool:
    try:
        b"".decode(name)
        return True
    except LookupError:
        return False


def raw_is_utf8(data: bytes) -> bool:
    # Only interpret unescaped high bytes if every run is valid UTF-8.
    try:
        for run in re.findall(rb"[\x80-\xff]+", data):
            run.decode("utf-8")
        return True
    except UnicodeDecodeError:
        return False


class RTFReader:
    def __init__(self):
        self.out: list[str] = []
        self.pending = bytearray()
        self.stack: list[tuple[bool, int, int | None, bool]] = []
        self.skip = False
        self.uc = 1
        self.font: int | None = None
        self.default = "cp1252"
        self.fonts: dict[int, str] = {}
        self.in_fonttbl = False
        self.tblfont: int | None = None
        self.drop = 0
        self.star = False

    def flush(self):
        if self.pending:
            enc = self.fonts.get(self.font, self.default) if self.font is not None else self.default
            if enc != "symbol":
                self.out.append(self.pending.decode(enc, "replace"))
            self.pending.clear()

    def group(self, brace: str):
        self.flush()
        if brace == "{":
            self.stack.append((self.skip, self.uc, self.font, self.in_fonttbl))
            self.star = False
        else:
            if self.stack:
                self.skip, self.uc, self.font, self.in_fonttbl = self.stack.pop()
            self.drop = 0

    def font_definition(self, word: str, arg: str | None):
        if word == "f" and arg:
            self.tblfont = int(arg)
            return
        if self.tblfont is None:
            return
        if word == "ftech":
            self.fonts[self.tblfont] = "symbol"
        elif word == "fcharset" and arg:
            enc = CHARSET.get(int(arg))
            if enc and codec_ok(enc):
                self.fonts[self.tblfont] = enc
        elif word == "cpg" and arg and codec_ok("cp" + arg):
            self.fonts[self.tblfont] = "cp" + arg

    def control_word(self, word: str, arg: str | None):
        starred, self.star = self.star, False
        if word == "bin" and arg:
            return
        if self.in_fonttbl:
            self.font_definition(word, arg)
        elif word == "fonttbl":
            self.in_fonttbl = self.skip = True
        elif word.lower() in SKIP or starred:
            self.skip = True
        else:
            self.text_control(word, arg)

    def write_character(self, char: str):
        self.flush()
        if not self.skip:
            self.out.append(char)

    def text_control(self, word: str, arg: str | None):
        if word == "ansicpg" and arg and codec_ok("cp" + arg):
            self.default = "cp" + arg
        elif word == "mac":
            self.default = "mac_roman"
        elif word == "pc":
            self.default = "cp437"
        elif word == "uc" and arg:
            self.uc = int(arg)
        elif word == "f" and arg:
            self.flush()
            self.font = int(arg)
        elif word == "u" and arg:
            self.write_unicode(int(arg))
        elif word in SPECIAL:
            self.write_character(SPECIAL[word])

    def write_unicode(self, code: int):
        self.flush()
        if not self.skip:
            self.out.append(chr(code + 65536 if code < 0 else code))
        self.drop = self.uc

    def skip_character(self) -> bool:
        if self.drop > 0:
            self.drop -= 1
            return True
        return self.skip

    def symbol(self, symbol: str):
        self.star = symbol == "*"
        if self.star or self.skip_character():
            return
        replacement = {"~": "\u00a0", "\r": "\n", "\n": "\n", "{": "{", "}": "}", "\\": "\\"}.get(
            symbol
        )
        if replacement is not None:
            self.flush()
            self.out.append(replacement)

    def read(self, data: bytes) -> str:
        raw_utf8 = raw_is_utf8(data)
        for match in TOKEN.finditer(data.decode("latin-1")):
            word, arg, hexbyte, symbol, brace, raw, char = match.groups()
            if brace is not None:
                self.group(brace)
            elif word is not None:
                self.control_word(word, arg)
            elif symbol is not None:
                self.symbol(symbol)
            else:
                self.star = False
                if hexbyte is not None and not self.skip_character():
                    self.pending.append(int(hexbyte, 16))
                elif raw is not None and raw_utf8 and not self.skip:
                    self.flush()
                    self.out.append(raw.encode("latin-1").decode("utf-8"))
                elif char is not None and not self.skip_character():
                    self.flush()
                    self.out.append(char)
        self.flush()
        # Join UTF-16 surrogate pairs written as two Unicode control words.
        return "".join(self.out).encode("utf-16", "surrogatepass").decode("utf-16", "replace")


def rtf_text(data: bytes) -> str:
    return RTFReader().read(data)
