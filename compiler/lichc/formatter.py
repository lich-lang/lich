"""`lich fmt`: formato canónico seguro (indentación, espacios, líneas en blanco)."""
import re


def _split_code_comment(line):
    """Separa código y comentario respetando textos entre comillas."""
    in_str = False
    i = 0
    while i < len(line):
        ch = line[i]
        if ch == "\\" and in_str:
            i += 2
            continue
        if ch == '"':
            in_str = not in_str
        elif ch == "#" and not in_str:
            return line[:i], line[i:]
        i += 1
    return line, ""


def _space_commas(code):
    out = []
    in_str = False
    i = 0
    while i < len(code):
        ch = code[i]
        if ch == "\\" and in_str:
            out.append(code[i:i + 2])
            i += 2
            continue
        if ch == '"':
            in_str = not in_str
        if not in_str and ch == "," and i + 1 < len(code) and code[i + 1] not in " \n":
            out.append(", ")
            i += 1
            continue
        out.append(ch)
        i += 1
    return "".join(out)


def format_source(src):
    src = src.replace("\r\n", "\n").replace("\t", "    ")
    lines = src.split("\n")
    out = []
    stack = [0]
    blank = 0
    in_triple = False
    for raw in lines:
        if in_triple:
            out.append(raw.rstrip())
            if raw.count('"""') % 2 == 1:
                in_triple = False
            continue
        stripped = raw.strip()
        if not stripped:
            blank += 1
            continue
        width = len(raw) - len(raw.lstrip(" "))
        if width > stack[-1]:
            stack.append(width)
        else:
            while len(stack) > 1 and width < stack[-1]:
                stack.pop()
        level = len(stack) - 1
        if blank and out:
            out.append("")
            if blank > 1 and level == 0:
                out.append("")
        blank = 0
        code, comment = _split_code_comment(stripped)
        code = _space_commas(code.rstrip())
        code = re.sub(r"\s+$", "", code)
        if comment and code:
            line = f"{code}  {comment.strip()}"
        else:
            line = code or comment.strip()
        out.append("    " * level + line)
        if stripped.count('"""') % 2 == 1:
            in_triple = True
    while out and not out[-1]:
        out.pop()
    return "\n".join(out) + "\n"
