"""Build and verify a self-contained, read-only test guide using the same cases as F1."""
import argparse
from html import escape
from pathlib import Path
import re
from string import Template
from zipfile import ZipFile, ZIP_DEFLATED

ROOT = Path(__file__).resolve().parents[1]
DOCS = ROOT / "docs/testing"
SAMPLES = ROOT / "data/samples"
ASSETS = (
    "course-check.csv", "course-check.tsv", "course-invalid-duplicate.csv",
    "track-observation-template.csv", "history-template.csv", "overhead-crossing.csv",
    "ngsim/us101.csv", "ngsim/README.md", "uzh-fpv/uzh-leica-indoor-forward-3.csv",
    "uzh-fpv/README.md", "uzh-fpv/conversion.json",
)


def inline(text):
    marked = re.sub(r"\*\*([^*]+)\*\*", r"<strong>\1</strong>", escape(text))
    return re.sub(r"\[([^\]]+)\]\(\.\./\.\./data/samples/([a-zA-Z0-9._/-]+)\)",
                  r'<a href="samples/\2" download>\1</a>', marked)


def read_cases():
    manual = (DOCS / "manual-test-cases.md").read_text(encoding="utf-8")
    inventory = (DOCS / "feature-inventory.md").read_text(encoding="utf-8")
    pattern = r"^\| ([A-Z]+-\d{2}) \|"
    ids = re.findall(pattern, inventory, re.M)
    cases = {}
    for line in manual.splitlines():
        if not re.match(pattern, line):
            continue
        code, operation, expected, state = (s.strip() for s in line.strip("|").split("|"))
        _, title, steps = operation.split("**", 2)
        if code in cases or not (title and steps.strip() and expected) or state != "待填写":
            raise ValueError(f"Invalid or duplicate case {code}")
        cases[code] = (
            f'<article id="{code}"><h3><a href="#{code}">{code}</a>{escape(title)}</h3>'
            f'<p>{inline(steps.strip())}</p><p class="expect"><b>预期</b> {inline(expected)}</p></article>'
        )
    if not cases or sorted(ids) != sorted(cases):
        raise ValueError("The test guide and inventory must have identical case IDs")
    troubleshooting = manual.split("| 待填写 |")[-1].strip()
    intro, commands, more = troubleshooting.split(chr(96) * 3)
    commands = commands.removeprefix("powershell").strip()
    ops = f"<p>{inline(intro)}</p><pre>{escape(commands)}</pre><p>{inline(more)}</p>"
    return cases, ops


def guide():
    # first-run.md uses a small, deliberately constrained Markdown subset in Qt.
    items, links = [], []
    for raw in (DOCS / "first-run.md").read_text(encoding="utf-8").splitlines():
        line = raw.strip()
        if line.startswith("## "):
            anchor = "step-" + str(len(links) + 1)
            links.append(f'<a href="#{anchor}">{escape(line[3:])}</a>')
            items.append(f'<h2 id="{anchor}">{escape(line[3:])}</h2>')
        elif line and not line.startswith("# "):
            items.append("<p>" + inline(re.sub(r"^- ", "• ", line)) + "</p>")
    return "".join(items), "".join(links)


def build(version, target):
    cases, ops = read_cases()
    steps, links = guide()
    template = Template((DOCS / "test-kit.html.in").read_text(encoding="utf-8"))
    html = template.substitute(version=version, count=len(cases), links=links, steps=steps,
                               cases="\n".join(cases.values()), ops=ops)
    assets = {f"samples/{name}": (SAMPLES / name).read_bytes() for name in ASSETS}
    if re.search(r"\[[^\]]+\]\([^)]+\)", html):
        raise ValueError("Unresolved Markdown link in the offline manual")
    # No network requests, no implicit user files, and no unreviewed directory globbing.
    for url in re.findall(r'(?:href|src)="([^"]+)"', html):
        if url.startswith("#") and f'id="{url[1:]}"' in html:
            continue
        if url not in assets:
            raise ValueError(f"Broken link {url}")
    assets["index.html"] = html.encode("utf-8")
    target.parent.mkdir(parents=True, exist_ok=True)
    with ZipFile(target, "x", ZIP_DEFLATED) as archive:
        for name, data in assets.items():
            archive.writestr(name, data)
    with ZipFile(target) as archive:
        if archive.testzip() or set(archive.namelist()) != set(assets):
            raise ValueError("Unexpected archive contents")
        for name, data in assets.items():
            if archive.read(name) != data:
                raise ValueError(f"Changed content: {name}")
    print(f"Verified {target} ({len(cases)} cases, {len(assets)} files)")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output-dir", type=Path, default=ROOT / "build/test-kit")
    args = parser.parse_args()
    cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
    app_version = re.search(r"project\(DroneExperiment VERSION (\d+\.\d+\.\d+)\b", cmake)[1]
    build(app_version, args.output_dir / f"OUC-Radar-Workbench-{app_version}-test-kit.zip")
