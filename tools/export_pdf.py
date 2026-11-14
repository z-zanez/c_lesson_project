"""Build the report with reportlab, markdown-it-py, pypdf and Pillow."""
from pathlib import Path
from xml.sax.saxutils import escape
import re
from markdown_it import MarkdownIt
from PIL import Image as PILImage
from pypdf import PdfReader
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.lib import colors
from reportlab.lib.styles import ParagraphStyle
from reportlab.lib.pagesizes import A4
from reportlab.platypus import SimpleDocTemplate, Paragraph, Spacer, Table, TableStyle, Image, Preformatted, KeepTogether, PageBreak

ROOT = Path(__file__).resolve().parents[1]
source = ROOT / "设计文档.md"
original = source.read_bytes()
tokens = MarkdownIt("commonmark").enable("table").parse(original.decode("utf-8"))
font = ROOT / "vendor/fonts/wqy-microhei.ttc"
pdfmetrics.registerFont(TTFont("CJK", str(font), subfontIndex=0))
pdfmetrics.registerFont(TTFont("CodeCJK", str(font), subfontIndex=1))
pdfmetrics.registerFontFamily("CJK", normal="CJK", bold="CJK", italic="CJK", boldItalic="CJK")
WIDTH = A4[0] - 84
styles = {
    "h1": ParagraphStyle("h1", fontName="CJK", fontSize=18, leading=27, spaceAfter=15, wordWrap="CJK", keepWithNext=True),
    "h2": ParagraphStyle("h2", fontName="CJK", fontSize=14, leading=21, spaceBefore=14, spaceAfter=8, keepWithNext=True),
    "h3": ParagraphStyle("h3", fontName="CJK", fontSize=11.5, leading=18, spaceBefore=9, spaceAfter=6, keepWithNext=True),
    "body": ParagraphStyle("body", fontName="CJK", fontSize=10, leading=16, spaceAfter=8, wordWrap="CJK"),
    "cell": ParagraphStyle("cell", fontName="CJK", fontSize=9, leading=14, wordWrap="CJK"),
    "code": ParagraphStyle("code", fontName="CodeCJK", fontSize=8.5, leading=12.5, leftIndent=8, spaceAfter=8),
    "caption": ParagraphStyle("caption", fontName="CJK", fontSize=9, leading=14, alignment=1, spaceBefore=4, spaceAfter=10),
}

def inline(children):
    parts = []
    for child in children or []:
        if child.type in ("text", "code_inline"):
            parts.append(escape(child.content))
        elif child.type in ("softbreak", "hardbreak"):
            parts.append("<br/>")
        elif child.type == "link_open":
            href = child.attrGet("href")
            if not href.startswith(("https://", "http://", "#")):
                from urllib.parse import quote
                href = "https://github.com/z-zanez/c_lesson_project/blob/main/" + quote(href)
            parts.append('<link href="' + escape(href, {'"': '&quot;'}) + '" color="#245b55">')
        elif child.type == "link_close":
            parts.append("</link>")
        elif child.type in ("strong_open", "strong_close", "em_open", "em_close"):
            parts.append({"strong_open": "<b>", "strong_close": "</b>", "em_open": "<i>", "em_close": "</i>"}[child.type])
        elif child.type != "image":
            raise ValueError(child.type)
    return "".join(parts)

story = []
i = 0
screenshots = 0
while i < len(tokens):
    token = tokens[i]
    if token.type == "heading_open":
        if tokens[i + 1].content == "UML 类图":
            story.append(PageBreak())
        story.append(Paragraph(inline(tokens[i + 1].children), styles[token.tag]))
        i += 3
    elif token.type == "paragraph_open":
        children = tokens[i + 1].children
        images = [child for child in children if child.type == "image"]
        if images:
            image = images[0]
            path = ROOT / image.attrGet("src")
            with PILImage.open(path) as bitmap:
                w, h = bitmap.size
            is_board = path.name.startswith("gui_")
            if is_board and screenshots % 2 == 0:
                story.append(PageBreak())
            scale = min((464 if is_board else WIDTH) / w, (650 if not is_board else 340) / h)
            story.append(KeepTogether([Image(str(path), width=w * scale, height=h * scale), Paragraph(escape(image.content), styles["caption"])]))
            if is_board:
                screenshots += 1
        else:
            story.append(Paragraph(inline(children), styles["body"]))
        i += 3
    elif token.type == "fence":
        code = token.content.rstrip("\n")
        for line in code.splitlines():
            if pdfmetrics.stringWidth(line, "CodeCJK", 8.5) > WIDTH - 8:
                raise ValueError("Code line exceeds page width")
        story.append(Preformatted(code, styles["code"]))
        i += 1
    elif token.type == "table_open":
        rows = []
        i += 1
        while tokens[i].type != "table_close":
            child = tokens[i]
            if child.type == "tr_open":
                row = []
            elif child.type == "inline":
                row.append(Paragraph(inline(child.children), styles["cell"]))
            elif child.type == "tr_close":
                rows.append(row)
            i += 1
        count = len(rows[0])
        widths = [WIDTH * .39, WIDTH * .61] if count == 2 else [WIDTH / count] * count
        table = Table(rows, colWidths=widths, repeatRows=1, hAlign="LEFT")
        table.setStyle(TableStyle([
            ("GRID", (0, 0), (-1, -1), .4, colors.HexColor("#aab9b3")),
            ("BACKGROUND", (0, 0), (-1, 0), colors.HexColor("#edf3ef")),
            ("VALIGN", (0, 0), (-1, -1), "TOP"),
            ("LEFTPADDING", (0, 0), (-1, -1), 6), ("RIGHTPADDING", (0, 0), (-1, -1), 6),
            ("TOPPADDING", (0, 0), (-1, -1), 5), ("BOTTOMPADDING", (0, 0), (-1, -1), 5),
        ]))
        story.extend([table, Spacer(1, 8)])
        i += 1
    else:
        raise ValueError("Unsupported Markdown block: " + token.type)

def footer(canvas, doc):
    canvas.saveState()
    canvas.setFont("CJK", 8)
    canvas.setFillColor(colors.HexColor("#65716d"))
    canvas.drawCentredString(A4[0] / 2, 22, str(doc.page))
    canvas.restoreState()

output = ROOT / "设计文档.pdf"
document = SimpleDocTemplate(str(output), pagesize=A4, leftMargin=42, rightMargin=42,
                            topMargin=38, bottomMargin=38, title=tokens[1].content, author="周峥")
document.build(story, onFirstPage=footer, onLaterPages=footer)
reader = PdfReader(output)
normalize = lambda value: re.sub(r"\s+", "", value)
actual = normalize("".join(page.extract_text() for page in reader.pages))
expected = []
for token in tokens:
    if token.type == "inline":
        expected.extend(child.content for child in token.children or [] if child.type in ("text", "code_inline"))
    elif token.type == "fence":
        expected.append(token.content)
missing = [value for value in expected if normalize(value) not in actual]
if missing or source.read_bytes() != original:
    raise ValueError("PDF text verification failed: " + repr(missing))
print(f"Created {output.name}: {len(reader.pages)} pages; all Markdown text preserved.")
