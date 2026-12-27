"""Regenerate the Markdown copies of the reference material in docs/datasheets/.

Each original (PDF or saved web page) stays unchanged in a source/ folder. This
script converts it to Markdown beside that folder, with a metadata block at the
top, so AI agents and search tools can read it. Do not edit the generated files
by hand: change the conversion here and run the script again.

    pip install -r scripts/requirements-docs.txt
    python scripts/convert_references.py                 # every document
    python scripts/convert_references.py --only cc1101   # one document
    python scripts/convert_references.py --check         # fail if any output is out of date

PDFs are converted with docling, which keeps tables and multi-column layouts
readable. Saved web pages (MHTML) are reduced to their main HTML and converted
with markitdown. The output depends on the converter versions pinned in
requirements-docs.txt.
"""

from __future__ import annotations

import argparse
from dataclasses import dataclass
import email
from email import policy
import hashlib
from importlib import metadata
import json
from pathlib import Path
import sys
import tempfile

ROOT = Path(__file__).resolve().parent.parent
DATASHEETS = ROOT / "docs" / "datasheets"

NOT_RECORDED = "not recorded"


@dataclass(frozen=True)
class Document:
    key: str
    folder: str
    source: str
    output: str
    title: str
    publisher: str
    copyright: str
    added: str
    url: str = NOT_RECORDED
    retrieved: str = NOT_RECORDED
    # Old sites built from nested tables: flatten them so the text reads in order.
    layout_tables: bool = False


ITRON = "Copyright Itron. Included for reference."
RADIAN = "Copyright the Radian Association. Wayback Machine snapshot, included for reference."

DOCUMENTS = [
    Document(
        key="cc1101",
        folder="texas-instruments",
        source="CC1101 ACTIVE Low-power Sub-1 GHz wireless transceiver.pdf",
        output="cc1101.md",
        title="CC1101 Low-Power Sub-1 GHz RF Transceiver datasheet",
        publisher="Texas Instruments",
        copyright="Copyright Texas Instruments. Included for reference.",
        added="2025-10-27",
        url="https://www.ti.com/product/CC1101",
    ),
    Document(
        key="anyquest",
        folder="itron",
        source="AnyQuest_Enhanced_Cyble.pdf",
        output="anyquest-enhanced-cyble.md",
        title="AnyQuest Enhanced Cyble",
        publisher="Itron",
        copyright=ITRON,
        added="2026-07-08",
    ),
    Document(
        key="cyble-doc",
        folder="itron",
        source="Cyble - EU declaration of conformity - 2021-11.pdf",
        output="cyble-eu-declaration-of-conformity-2021-11.md",
        title="Cyble EU declaration of conformity (November 2021)",
        publisher="Itron",
        copyright=ITRON,
        added="2025-11-01",
    ),
    Document(
        key="dossier",
        folder="itron",
        source="CYBLE-RF-MAJ-2007 DOSSIER TECHNIQUE English Translation.pdf",
        output="cyble-rf-maj-2007-dossier-technique-en.md",
        title="Cyble RF technical file (MAJ 2007), English translation",
        publisher="Itron (Actaris)",
        copyright=ITRON,
        added="2025-11-01",
    ),
    Document(
        key="collector",
        folder="itron",
        source="EverBlu Collector Technical Information.pdf",
        output="everblu-collector-technical-information.md",
        title="EverBlu Collector technical information",
        publisher="Itron",
        copyright=ITRON,
        added="2025-11-01",
    ),
    Document(
        key="brochure",
        folder="itron",
        source="EverBlu Cyble Enhanced Brochure, English.pdf",
        output="everblu-cyble-enhanced-brochure-en.md",
        title="EverBlu Cyble Enhanced brochure (English)",
        publisher="Itron",
        copyright=ITRON,
        added="2025-11-01",
    ),
    Document(
        key="option-board",
        folder="itron",
        source="MFD (RADIAN user group) (433MHz).pdf",
        output="anyquest-everblu-option-board.md",
        title="AnyQuest / EverBlu option board (433 MHz radio module for heat, cooling and water meters)",
        publisher="Itron",
        copyright=ITRON,
        added="2025-11-01",
    ),
    Document(
        key="radian-association",
        folder="radian-association",
        source="The Association.mhtml",
        output="radianprotocol-the-association.md",
        title="Radian Association: the association",
        publisher="Radian Association (radianprotocol.com)",
        copyright=RADIAN,
        added="2026-07-09",
        url="https://web.archive.org/web/20010604082001/http://www.radianprotocol.com/association.htm",
        retrieved="2026-07-09",
        layout_tables=True,
    ),
    Document(
        key="radian-protocol",
        folder="radian-association",
        source="The Radian Protocol.mhtml",
        output="radianprotocol-the-radian-protocol.md",
        title="Radian Association: the Radian protocol",
        publisher="Radian Association (radianprotocol.com)",
        copyright=RADIAN,
        added="2026-07-09",
        url="https://web.archive.org/web/20010604094756/http://www.radianprotocol.com/protocol.htm",
        retrieved="2026-07-09",
        layout_tables=True,
    ),
    Document(
        key="radian-standard",
        folder="radian-association",
        source="standard radio protocol.mhtml",
        output="radianprotocol-standard-radio-protocol.md",
        title="Radian Association: standard radio protocol",
        publisher="Radian Association (radianprotocol.com)",
        copyright=RADIAN,
        added="2026-07-09",
        url="https://web.archive.org/web/20010604094756/http://www.radianprotocol.com/protocol.htm",
        retrieved="2026-07-09",
        layout_tables=True,
    ),
    Document(
        key="radian-rules",
        folder="radian-association",
        source="Radian Intern Rules.mhtml",
        output="radianprotocol-intern-rules.md",
        title="Radian Association: internal rules",
        publisher="Radian Association (radianprotocol.com)",
        copyright=RADIAN,
        added="2026-07-09",
        url="https://web.archive.org/web/20010604100510/http://www.radianprotocol.com/rules.htm",
        retrieved="2026-07-09",
        layout_tables=True,
    ),
    Document(
        key="maison-simon",
        folder="maison-simon",
        source="maison2_ water_counter_water_counter [The WIKI of Maison Simon].mhtml",
        output="water-counter-wiki.md",
        title="Water counter (compteur d'eau), the WIKI of Maison Simon",
        publisher="La Maison Simon wiki",
        copyright="Copyright its authors. The site is offline; saved copy included for reference.",
        added="2025-01-20",
        url="https://www.lamaisonsimon.fr/wiki/doku.php?id=maison2:compteur_d_eau:compteur_d_eau",
        retrieved="2024-03-19",
    ),
]

# Page furniture that is not part of the document: the Wayback Machine toolbar,
# its Flash emulator (Ruffle), DokuWiki navigation and anything executable.
STRIP_SELECTORS = [
    "script",
    "style",
    "noscript",
    "template",
    "svg",
    "object",
    "embed",
    "ruffle-embed",
    "ruffle-player",
    "#wm-ipp-base",
    "#wm-ipp-print",
    "#donato",
    "#dokuwiki__header",
    "#dokuwiki__aside",
    "#dokuwiki__footer",
    "#dokuwiki__pagetools",
    ".dokuwiki .breadcrumbs",
    ".docInfo",
]


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def mhtml_to_html(path: Path, layout_tables: bool = False) -> str:
    """Return the main HTML part of a saved MHTML page, without page furniture."""
    from bs4 import BeautifulSoup

    message = email.message_from_bytes(path.read_bytes(), policy=policy.default)
    for part in message.walk():
        if part.get_content_type() == "text/html":
            # The HTML part often declares no MIME charset, so get_content() would
            # decode it as ASCII; pass the raw bytes and let BeautifulSoup detect it.
            soup = BeautifulSoup(part.get_payload(decode=True), "html.parser")
            for selector in STRIP_SELECTORS:
                for element in soup.select(selector):
                    element.decompose()
            for image in soup.find_all("img"):
                if image.get("src", "").startswith(("cid:", "data:")):
                    image.decompose()
            if layout_tables:
                for element in soup.find_all(
                    ["table", "thead", "tbody", "tfoot", "tr", "td", "th"]
                ):
                    element.name = "div"
                    element.attrs = {}
            content = soup.select_one("#dokuwiki__content") or soup.body or soup
            return str(content)
    raise ValueError(f"{path} has no text/html part")


def convert_markitdown(path: Path) -> str:
    from markitdown import MarkItDown

    return MarkItDown(enable_plugins=False).convert(str(path)).text_content


def convert_docling(path: Path) -> str:
    from docling.datamodel.base_models import InputFormat
    from docling.datamodel.pipeline_options import PdfPipelineOptions
    from docling.document_converter import DocumentConverter, PdfFormatOption

    options = PdfPipelineOptions(do_ocr=False, do_table_structure=True)
    converter = DocumentConverter(
        format_options={InputFormat.PDF: PdfFormatOption(pipeline_options=options)}
    )
    return converter.convert(str(path)).document.export_to_markdown(
        escape_html=False,
        compact_tables=True,
        page_break_placeholder="<!-- page break -->",
    )


def convert(doc: Document) -> str:
    source = DATASHEETS / doc.folder / "source" / doc.source
    if source.suffix == ".mhtml":
        converter = "markitdown"
        with tempfile.TemporaryDirectory() as tmp:
            html = Path(tmp) / "page.html"
            html.write_text(mhtml_to_html(source, doc.layout_tables), encoding="utf-8")
            body = convert_markitdown(html)
    else:
        converter = "docling"
        body = convert_docling(source)

    lines = [line.rstrip() for line in body.replace("\r\n", "\n").split("\n")]
    # Collapse runs of blank lines left by layout-heavy pages.
    cleaned: list[str] = []
    for line in lines:
        if line or (cleaned and cleaned[-1]):
            cleaned.append(line)
    text = "\n".join(cleaned).strip()

    fields = {
        "title": doc.title,
        "publisher": doc.publisher,
        "source_file": f"source/{doc.source}",
        "source_sha256": sha256(source),
        "source_url": doc.url,
        "retrieved": doc.retrieved,
        "added_to_repository": doc.added,
        "copyright": doc.copyright,
        "converter": f"{converter} {metadata.version(converter)}",
        "generated_by": "scripts/convert_references.py",
    }
    header = ["---"] + [
        f"{name}: {json.dumps(value, ensure_ascii=False)}"
        for name, value in fields.items()
    ]
    header += [
        "---",
        "",
        (
            f"> Generated from [the original](<source/{doc.source}>) by `scripts/convert_references.py`. "
            "Do not edit by hand. The original is authoritative: check tables, figures and numbers against it."
        ),
        "",
    ]
    return "\n".join(header) + "\n" + text + "\n"


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument(
        "--only",
        action="append",
        choices=[d.key for d in DOCUMENTS],
        help="convert only this document",
    )
    parser.add_argument(
        "--check", action="store_true", help="fail if any generated file is out of date"
    )
    args = parser.parse_args()

    stale = []
    for doc in DOCUMENTS:
        if args.only and doc.key not in args.only:
            continue
        output = DATASHEETS / doc.folder / doc.output
        print(f"{doc.key}: {output.relative_to(ROOT)}", flush=True)
        text = convert(doc)
        if args.check:
            if not output.exists() or output.read_text(encoding="utf-8") != text:
                stale.append(output.relative_to(ROOT))
        else:
            output.write_text(text, encoding="utf-8", newline="\n")

    if stale:
        print("Out of date (run scripts/convert_references.py):", *stale, sep="\n  ")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
