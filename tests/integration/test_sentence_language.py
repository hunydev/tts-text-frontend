"""The language of a sentence in Latin letters (src/language/latin_language.c). Sentences written for
this test; the larger evaluation sets are local data (docs/european-stage0.ko.md)."""
import subprocess
import sys
from pathlib import Path

tool, resources = sys.argv[1:3]
root = Path(__file__).resolve().parents[2]
CASES = {
    "es": ["Hoy cerramos a las 14:00 por inventario.", "Reunión aplazada", "El billete cuesta 12,50 €.",
           "¿Cuántos años tiene tu hermana?", "PROHIBIDO FUMAR", "Vivo en la calle Mayor, 25, 3.º B."],
    "pt": ["A loja abre às 9h e fecha às 18h.", "Reunião adiada", "O bilhete custa 12,50 €.",
           "Pagamento em 3x sem juros de R$ 49,90", "Quantos anos tem a tua irmã?", "Não há vagas"],
    "it": ["Il negozio apre alle 9 e chiude alle 18.", "Riunione rinviata", "Il biglietto costa 12,50 €.",
           "Quanti anni ha tua sorella?", "VIETATO FUMARE", "L'incontro è fissato per il 3 maggio."],
    "fr": ["Le magasin ouvre à 9 h et ferme à 18 h.", "Réunion reportée", "Le billet coûte 12,50 €.",
           "Quel âge a ta sœur ?", "DÉFENSE DE FUMER", "La salinité dépasse 35 ‰ en juin."],
    "de": ["Der Laden öffnet um 9 Uhr und schließt um 18 Uhr.", "Besprechung verschoben", "Die Karte kostet 12,50 €.",
           "Das 3. Kapitel fehlt noch.", "Rechnungsnummer 2024-0815", "RAUCHEN VERBOTEN"],
    "vi": ["Cửa hàng mở cửa lúc 9 giờ sáng.", "Hình 4. Bản đồ khu vực", "Vé có giá 120.000 đồng."],
    "en": ["The shop opens at 9 and closes at 6.", "Meeting postponed", "Ibid., p. 12.", "See § 7.", "Fig. 4",
           "NO SMOKING", "August 14, 2009.", "Let g(x) = 3x + 2."],
}
# With no words of a language the request decides.
UNDECIDED = ["LG TV 2024", "NCT 127", "KBS 9", "Kia EV9 GT", "안녕 LG", "2024-05-03"]


def decide(request, lines):
    out = subprocess.run([tool, resources, request], input="\n".join(lines) + "\n", capture_output=True,
                         text=True, encoding="utf-8", check=True).stdout.splitlines()
    assert len(out) == len(lines), (len(out), len(lines))
    return out


failures = []
rows = [(language, text) for language, texts in CASES.items() for text in texts]
for request in ("ko-KR", "en-US"):
    for (language, text), got in zip(rows, decide(request, [t for _, t in rows])):
        if any(tag[:2] != language for tag in got.split(",")):
            failures.append((request, language, got, text))
    for text, got in zip(UNDECIDED, decide(request, UNDECIDED)):
        if any(tag not in (request, "und", "ko-KR") for tag in got.split(",")):
            failures.append((request, "undecided", got, text))
assert not failures, failures
subprocess.run([sys.executable, str(root / "tools/quality/build_sentence_grams.py"), "--check"], check=True)
print(len(rows) * 2 + len(UNDECIDED) * 2, "sentence languages")
