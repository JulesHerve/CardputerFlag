#!/usr/bin/env python3
"""Fetches facts about the places in the app's packs and writes data/facts.json.

Capital, population, area and local name come from Wikidata (CC0). The year the flag was
adopted comes from the box on the flag's English Wikipedia article, else from Wikidata. What
the colours and symbols mean is an excerpt of that article (CC BY-SA 4.0), kept with its title.

    python tools/fetch_facts.py <cache folder>

Every reply is kept in the cache folder, so running it again only asks for what is missing.
It stops if the downloads pass LIMIT.
"""
from __future__ import annotations

import gzip
import hashlib
import json
import re
import sys
import time
import unicodedata
import urllib.error
import urllib.parse
import urllib.request
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from app_repo import app_repo  # noqa: E402

ROOT = HERE.parent
OUT = ROOT / "data" / "facts.json"
SPARQL = "https://query.wikidata.org/sparql"
WIKIPEDIA = "https://en.wikipedia.org/w/api.php"
AGENT = "FlagFactsFetcher/1.0"
LIMIT = 10_000_000  # bytes over the network
MEANING = 1300      # characters of an excerpt, at most

# Places where the app shows another flag than the one Wikipedia and Wikidata call current
# (the notes in tools/manifests say which), so nothing about "the flag" is taken for them.
OTHER_FLAG = {
    "world-countries/AF", "ae-emirates/AE-FU", "gb-countries/GB-NIR",
    "fr-regions/FR-971", "fr-regions/FR-973", "fr-regions/FR-974", "fr-regions/FR-976",
    "territories/NC", "territories/PM", "territories/BL", "territories/MF", "territories/HM",
}

# What the device's fonts can draw (as in make_fonts.py), plus the line break.
DRAWABLE = set(range(32, 127)) | set(range(160, 384)) | {
    0x0218, 0x0219, 0x021A, 0x021B, 0x02BB, 0x02BC, 0x1E25, 0x1E29, 0x1E63, 0x1E92, 0x1EA1, 0x1EC5,
    0x2013, 0x2014, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2026, 0x2116, 0x2192, 0x2191, 0x203A,
}
SPELT = {0x2010: "-", 0x2011: "-", 0x2012: "–", 0x2212: "-", 0x2009: " ", 0x202F: " ", 0x2002: " ",
         0x2003: " ", 0x200A: " ", 0x2032: "'", 0x2033: '"', 0x200B: "", 0x200E: "", 0x200F: "", 0xAD: ""}


class Web:
    def __init__(self, cache: Path):
        self.cache = cache
        cache.mkdir(parents=True, exist_ok=True)
        self.spent_file = cache / "bytes.txt"
        self.spent = int(self.spent_file.read_text()) if self.spent_file.is_file() else 0

    def get(self, url: str, params: dict, pause: float) -> dict:
        body = urllib.parse.urlencode(params)
        saved = self.cache / (hashlib.sha1(f"{url}?{body}".encode()).hexdigest() + ".json")
        if saved.is_file():
            return json.loads(saved.read_text(encoding="utf-8"))
        for attempt in range(8):
            if self.spent >= LIMIT:
                sys.exit(f"Stopped: {self.spent / 1e6:.1f} MB downloaded, the limit")
            time.sleep(pause)
            request = urllib.request.Request(
                f"{url}?{body}", headers={"User-Agent": AGENT, "Accept-Encoding": "gzip"})
            try:
                with urllib.request.urlopen(request, timeout=120) as reply:
                    raw = reply.read()
                    packed = reply.headers.get("Content-Encoding") == "gzip"
            except urllib.error.HTTPError as error:
                if error.code not in (429, 500, 502, 503, 504):
                    raise
                wait = int(error.headers.get("Retry-After") or 0) or 10 * (attempt + 1)
                print(f"  {error.code}: waiting {wait} s", flush=True)
                time.sleep(wait)
                continue
            except (urllib.error.URLError, TimeoutError) as error:
                print(f"  {error}: trying again", flush=True)
                time.sleep(10)
                continue
            self.spent += len(raw)
            self.spent_file.write_text(str(self.spent))
            data = json.loads(gzip.decompress(raw) if packed else raw)
            saved.write_text(json.dumps(data), encoding="utf-8")
            return data
        sys.exit(f"Gave up on {url}")

    def sparql(self, query: str, items: list, size: int = 200):
        for at in range(0, len(items), size):
            values = " ".join(items[at : at + size])
            data = self.get(SPARQL, {"format": "json", "query": query % values}, 1.0)
            for row in data["results"]["bindings"]:
                yield {key: cell["value"] for key, cell in row.items()}


def qid(uri: str) -> str:
    return uri.rsplit("/", 1)[-1]


def clean(text: str) -> str:
    """The text with only what the fonts can draw."""
    text = unicodedata.normalize("NFC", text).translate(SPELT).replace("\xa0", " ")
    # A bracket holding another script goes as a whole, not just the letters in it.
    text = re.sub(r"\s*\([^()]*\)", lambda m: m[0] if all(ord(c) in DRAWABLE for c in m[0]) else "", text)
    text = "".join(c for c in text if ord(c) in DRAWABLE)
    return re.sub(r"\s+([,.;:])", r"\1", re.sub(r"\s+", " ", text)).strip()


def latin(text: str) -> bool:
    return bool(text) and all(ord(c) in DRAWABLE for c in unicodedata.normalize("NFC", text).translate(SPELT))


# ---- What an article says the flag means ----

MEANS = re.compile(r"\b(symboli[sz]|represent(?!ative)|stands? for|signif|denot|reflects?|evok|commemorat|recalls?|"
                   r"meaning|honou?rs?|associated with|refers? to|alludes?)", re.I)
# A sentence that opens on a colour or a charge is usually saying what it is there for.
OPENS = re.compile(r"(The |Its )?(red|white|blue|green|yellow|gold(en)?|black|orange|colou?rs?|stars?|sun|cross|"
                   r"crescent)\b", re.I)
MEASURES = re.compile(r"proportion|ratio|\bhoist\b|width|height|offset|\\bunits?\\b|\\bedge\\b|Union (Flag|Jack) has", re.I)
# Emoji, stamps and other flags: true, but not about what this one means.
ASIDE = re.compile(r"Unicode|emoji|postage|\bpoem\b|their own flag|pictorial representation|Proclamation|"
                   r"designated use|protesting|officially represented|\bflag is used in\b")
# Dates, decrees and court cases: the flag's history, not its meaning.
STORY = re.compile(r"^(In|On|During|After|Before|Since|By|From|Until) [^,]{0,30}\b(1\d{3}|20\d\d)\b|\bdecree\b")
GOOD_HEADING = re.compile(r"symbol|meaning|colou?rs|interpretation", re.I)
FAIR_HEADING = re.compile(r"design|description|emblem|flag", re.I)
JUNK = re.compile(r"RGB|CMYK|Pantone|\bHex\b|\bHSV\b|displaystyle|#[0-9A-Fa-f]{6}|https?:|\{|\}")


def sections(text: str):
    """(heading, body) of a plain-text extract; the lead has an empty heading."""
    heading, body = "", []
    for line in text.split("\n"):
        match = re.match(r"^(=+)\s*(.*?)\s*=+$", line)
        if match:
            yield heading, body
            heading, body = match[2], []
        elif line.strip():
            body.append(line.strip())
    yield heading, body


def sentences(paragraphs):
    for paragraph in paragraphs:
        for piece in re.split(r"(?<=[.!?])(?<!\b[A-Z]\.)(?<!\bSt\.)(?<!\bc\.)\s+(?=[\"'“A-Z])", paragraph):
            yield piece


def meaning(text: str) -> str:
    parts = list(sections(text))
    skip = re.compile(r"see also|references|notes|external|gallery|other flags|variants|historical|history|"
                      r"former|protocol|proposals?|similar|related|usage|union|military|president|naval|"
                      r"popular culture|emoji", re.I)
    wanted = [body for head, body in parts if GOOD_HEADING.search(head) and not skip.search(head)]
    chosen = [s for body in wanted for s in sentences(body)
              if MEANS.search(s) or (OPENS.match(s) and not MEASURES.search(s))]
    if not any(MEANS.search(s) for s in chosen):
        # No section about it: the sentences elsewhere that say what something stands for.
        order = sorted((p for p in parts if not skip.search(p[0])),
                       key=lambda p: (not FAIR_HEADING.search(p[0]), p[0] != ""))
        chosen = [s for _, body in order for s in sentences(body) if MEANS.search(s)]
    out, seen = "", set()
    for sentence in chosen:
        sentence = clean(sentence)
        if (len(sentence) < 20 or sentence in seen or JUNK.search(sentence) or STORY.search(sentence) or ASIDE.search(sentence) or sentence[-1] not in ".!?\"'”"
                or re.search(r"\(\s*\)|\s\"\s*\"|:\.$", sentence)):
            continue
        if len(out) + len(sentence) + 1 > MEANING:
            break
        seen.add(sentence)
        out += (" " if out else "") + sentence
    return out if MEANS.search(out) else ""


# ---- The year on an article's box ----

# Words for a later tidying up, which isn't when the flag was taken up.
TIDY = re.compile(r"shade|proportion|ratio|standardi|specification|amend|modif|usage|current use|current colou?r|"
                  r"reaffirm|confirm|reunif", re.I)
CURRENT = re.compile(r"current (\w+[- ])?(design|version|pattern)", re.I)

# Where the box lists several years and the rule below picks the wrong one of them.
YEARS = {"world-countries/AT": 1945, "world-countries/AU": 1908, "world-countries/DE": 1949, "world-countries/NL": 1937,
         "world-countries/RU": 1993}


def adoption(wikitext: str) -> int:
    """The year the flag in the article's box took its present form, or 0."""
    text = re.sub(r"<!--.*?-->|<ref[^>]*/>|<ref.*?</ref>", "", wikitext, flags=re.S)
    text = re.sub(r"\{\{\s*(efn|sfn|cite|refn)[^{}]*(\{\{[^{}]*\}\}[^{}]*)*\}\}", "", text, flags=re.I)
    text = re.sub(r"\|\s*date\s*=\s*\w+ \d{4}", "", text)  # when a note was added, not the flag
    match = re.search(r"\|\s*(?:Adoption|Adopted)\s*=(.*?)(?=\n\s*\||\n\s*\}\}|\Z)", text, re.S | re.I)
    if not match:
        return 0
    # "1917 (standardised on 30 September 2017)": the aside goes, the year before it stays.
    value = re.sub(r"\([^()]*\)", lambda m: "" if TIDY.search(m[0]) and re.search(r"\d{4}", m[0]) else m[0], match[1])
    found = []
    for part in re.split(r"<br\s*/?>|\{\{br\}\}|;|\n|\*|\),|(?=\{\{\s*start date)", value, flags=re.I):
        years = [int(y) for y in re.findall(r"(?<![\d#:])(1\d{3}|20[0-2]\d)(?!\d)", part)]
        if years:
            found.append((max(years), part))
        elif found:  # a label on a line of its own belongs to the year above it
            found[-1] = (found[-1][0], found[-1][1] + part)
    current = [y for y, part in found if CURRENT.search(part)]
    return max(current or [y for y, part in found if not TIDY.search(part)], default=0)


def boxes(web: Web, titles: list) -> dict:
    """title -> the wikitext above the first heading of each article, fifty to a request."""
    out = {}
    for at in range(0, len(titles), 50):
        asked = titles[at : at + 50]
        data = web.get(WIKIPEDIA, {"action": "query", "format": "json", "formatversion": 2, "redirects": 1,
                                   "prop": "revisions", "rvprop": "content", "rvslots": "main", "rvsection": 0,
                                   "titles": "|".join(asked)}, 2.0)["query"]
        moved = {r["from"]: r["to"] for key in ("normalized", "redirects") for r in data.get(key, [])}
        texts = {p["title"]: p["revisions"][0]["slots"]["main"]["content"]
                 for p in data["pages"] if p.get("revisions")}
        for title in asked:
            there = moved.get(title, title)
            out[title] = texts.get(moved.get(there, there), "")
    return out


# ---- The places ----

def places(app: Path) -> dict:
    """"pack/region" -> (name, Wikidata item or "", ISO 3166-2 code or "") for places with a flag."""
    packs = app / "assets" / "packs"
    catalog = json.loads((packs / "catalog.json").read_text(encoding="utf-8"))
    out = {}
    for entry in (e for s in catalog["sections"] for e in s["packs"] if e.get("available")):
        pack = json.loads((packs / f"{entry['id']}.json").read_text(encoding="utf-8"))
        for region in pack["regions"]:
            item = region.get("wikidata") or ""
            code = region["id"] if re.fullmatch(r"[A-Z]{2}-[A-Z0-9]{1,3}", region["id"]) else ""
            if region["flag"] and (item or code):
                out[f"{pack['id']}/{region['id']}"] = (region["name"], item, code)
    return out


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    web = Web(Path(sys.argv[1]))
    found = places(app_repo() / "flaggapp")

    # Places the app has no item for, looked up by their ISO 3166-2 code.
    codes = sorted({f'"{code}"' for _, item, code in found.values() if code and not item})
    by_code = {r["code"]: qid(r["item"]) for r in web.sparql(
        "SELECT ?item ?code WHERE { VALUES ?code {%s} ?item wdt:P300 ?code }", codes)}
    items = {key: item or by_code.get(code, "") for key, (_, item, code) in found.items()}
    wanted = sorted({f"wd:{q}" for q in items.values() if re.fullmatch(r"Q\d+", q)})
    print(f"{len(found)} places, {len(wanted)} Wikidata items", flush=True)

    def gather(query):
        out = {}
        for row in web.sparql(query, wanted):
            out.setdefault(qid(row["item"]), []).append(row)
        return out

    capitals = gather("""SELECT ?item ?label ?rank WHERE { VALUES ?item {%s}
        ?item p:P36 ?s. ?s a wikibase:BestRank; ps:P36 ?c. FILTER NOT EXISTS { ?s pq:P582 ?end }
        ?c rdfs:label ?label FILTER(LANG(?label) = "en") }""")
    print("capitals", len(capitals), flush=True)
    people = gather("""SELECT ?item ?n ?date WHERE { VALUES ?item {%s}
        ?item p:P1082 ?s. ?s a wikibase:BestRank; ps:P1082 ?n. OPTIONAL { ?s pq:P585 ?date } }""")
    print("populations", len(people), flush=True)
    areas = gather("""SELECT ?item ?m2 WHERE { VALUES ?item {%s}
        ?item p:P2046 ?s. ?s a wikibase:BestRank; psn:P2046/wikibase:quantityAmount ?m2 }""")
    print("areas", len(areas), flush=True)
    natives = gather("""SELECT ?item ?name WHERE { VALUES ?item {%s} ?item wdt:P1705 ?name }""")
    officials = gather("""SELECT ?item ?name ?code WHERE { VALUES ?item {%s}
        ?item wdt:P37 ?language. ?language wdt:P424 ?code. ?item rdfs:label ?name FILTER(LANG(?name) = ?code) }""")
    print("local names", len(natives), len(officials), flush=True)
    # The place's flag now, and the year it was taken up: the statement's start date, else
    # the date the flag itself came into being. Dates vaguer than a year are left out.
    flags = gather("""SELECT ?item ?flag ?since ?born ?article WHERE { VALUES ?item {%s}
        ?item p:P163 ?s. ?s a wikibase:BestRank; ps:P163 ?flag. FILTER NOT EXISTS { ?s pq:P582 ?end }
        OPTIONAL { ?s pqv:P580 [ wikibase:timeValue ?since; wikibase:timePrecision ?p1 ] FILTER(?p1 >= 9) }
        OPTIONAL { ?flag p:P571/psv:P571 [ wikibase:timeValue ?born; wikibase:timePrecision ?p2 ] FILTER(?p2 >= 9) }
        OPTIONAL { ?article schema:about ?flag; schema:isPartOf <https://en.wikipedia.org/> } }""")
    print("flags", len(flags), flush=True)

    facts, articles = {}, {}
    for key, (name, _, _) in found.items():
        item = items[key]
        if not item:
            continue
        fact = {}
        names = sorted({clean(r["label"]) for r in capitals.get(item, []) if latin(r["label"])})
        if names:
            fact["capital"] = ", ".join(names[:3])
        rows = people.get(item, [])
        if rows:
            row = max(rows, key=lambda r: (r.get("date", ""), float(r["n"])))
            fact["population"] = int(float(row["n"]))
            if re.match(r"\d{4}-", row.get("date", "")):
                fact["counted"] = int(row["date"][:4])
        if areas.get(item):
            fact["area"] = round(float(areas[item][0]["m2"]) / 1e6, 2)
        # Its own name for itself, if the fonts can write it and it differs from the English one.
        for rows in (natives.get(item, []), officials.get(item, [])):
            local = []
            for row in rows:
                text = clean(row["name"]) if latin(row["name"]) else ""
                if text and text.casefold() != name.casefold() and text not in local:
                    local.append(text)
            if local:
                fact["local"] = ", ".join(sorted(local)[:2])
                break
        rows = flags.get(item, [])
        if rows:
            row = max(rows, key=lambda r: (r.get("since", ""), "article" in r))
            date = row.get("since") or row.get("born") or ""
            if key not in OTHER_FLAG and re.match(r"\d{4}-", date):
                fact["adopted"] = int(date[:4])
            if "article" in row and key not in OTHER_FLAG:
                title = urllib.parse.unquote(row["article"].rsplit("/", 1)[-1]).replace("_", " ")
                if "flag" in title.lower() and not title.startswith("List"):
                    articles[key] = title
        if fact:
            facts[key] = fact

    titles = sorted(set(articles.values()))
    print(f"{len(titles)} flag articles, {web.spent / 1e6:.1f} MB so far", flush=True)
    meanings = {}
    for number, title in enumerate(titles):
        data = web.get(WIKIPEDIA, {"action": "query", "format": "json", "formatversion": 2, "redirects": 1,
                                   "prop": "extracts", "explaintext": 1, "titles": title}, 0.6)
        page = data["query"]["pages"][0]
        meanings[title] = meaning(page.get("extract", ""))
        if (number + 1) % 50 == 0:
            print(f"  {number + 1}/{len(titles)} articles, {web.spent / 1e6:.1f} MB", flush=True)
    # The article's box names the year more reliably than Wikidata's date for the flag item.
    pages = boxes(web, titles)
    for key, title in articles.items():
        year = YEARS.get(key) or adoption(pages.get(title, ""))
        if year:
            facts.setdefault(key, {})["adopted"] = year
        if meanings.get(title):
            facts.setdefault(key, {}).update(meaning=meanings[title], article=title)

    OUT.parent.mkdir(exist_ok=True)
    OUT.write_text(json.dumps(facts, ensure_ascii=False, indent=0, sort_keys=True) + "\n", encoding="utf-8")
    counts = {k: sum(k in f for f in facts.values())
              for k in ("capital", "adopted", "meaning", "population", "area", "local")}
    print(f"{len(facts)} places: {counts}; {web.spent / 1e6:.1f} MB downloaded")


if __name__ == "__main__":
    main()
