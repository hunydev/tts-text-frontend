# 독일어 팩 (de-DE)

상태: **개발** (2026-12-29, 유럽어 5단계). 읽기 규칙은 [de-reading](european/de-reading.ko.md)을 따른다.
**실제 원어민 검수와 음성 청취 확인은 아직 받지 않았다.**

## 1. 구성

| 위치 | 맡은 일 |
|---|---|
| `src/european/` | 공통 읽기 틀: 이메일·URL, 약어, 글자 이름, 출력 ([스페인어 팩](spanish-pack.ko.md) 1절) |
| `languages/de-DE/numerals.c` | 기수, 서수, 분수, 연도 |
| `languages/de-DE/forms.c` | 쓰인 형태 읽기: 날짜, 시각, 금액, 단위, 서수, 합성어, 법령, 주소 |
| `resources/languages/de-DE/rules/` | 낱말 표 전체 (명사의 성 포함) |

수의 어순과 격 변화가 로망스어와 달라 형태 읽기를 따로 두었다. 공통 코드에는 선택 항목 `EU_GERMAN`과
함수 자리 `ttf_european_t.forms`만 더했다. 다른 팩은 쓰지 않는다.

## 2. 읽기 정책

- **1:** 뒤 명사의 성과 앞말의 격을 따른다. `Ich habe 1 Hund` einen, `mit 1 Hund` einem, `Dort liegt 1 Brief` ein.
- **서수:** 관사·전치사·명사의 성으로 정한다. `der 3.` dritte, `am 3.` dritten, `ein 3. Tag` dritter, `wurde 2.` Zweiter.
- **숫자 뒤 마침표:** 뒤 낱말이 문장을 여는 말이면 문장 끝이다(`Er ist 18. Sie ist 20.`).
- **연도:** 1100~1999는 hundert 단위(`1748` siebzehnhundertachtundvierzig), 2000부터는 zweitausend.
- **금액:** `14,90 €` vierzehn Euro neunzig, `0,50 €` fünfzig Cent.
- **시각:** `7:05 Uhr` sieben Uhr fünf.
- **전화·우편번호:** 한 자리씩, zwei(zwo는 쓰지 않는다).
- **로마 숫자:** 왕·교황은 관사와 서수(`Ludwigs XIV.` des Vierzehnten). `Malcolm X`는 그대로 둔다.
- **연도 쌍:** `2025/26`의 빗금은 읽지 않는다.

## 3. 문장 라우팅

- 자기 요청과 다른 요청의 규칙은 [이탈리아어 팩](italian-pack.ko.md) 3절과 같다.
- 독일어는 명사를 대문자로 쓰므로, 문장 안의 대문자 낱말도 독일어가 알고 영어가 모르면 독일어 낱말로 센다.
  독일어가 모르는 대문자 낱말(Leipzig, Pi)은 이름이므로 근거에도 반증에도 넣지 않는다.
- 한국어·일본어·중국어 문장 옆의 독일어 문장도 뚜렷하면 이 팩이 읽는다. es, pt, it, fr도 같다.

## 4. 알려진 한계

- 표에 없는 명사는 어미로 성을 짐작한다(`-ung` 여성, `-chen` 중성). 짐작할 수 없으면 1과 관사 없는 서수의 형태가 틀릴 수 있다.
- `Größe 42`, `Bitte 3 Stück.`처럼 낱말이 적은 줄은 한국어·영어 요청에서 넘어오지 않는다. 독일어 글은 `de-DE`로 요청하는 것이 좋다.
- `Ludwig XIV. regierte`처럼 소문자로 이어지는 로마 숫자를 한 문장으로 보는 것은 `de-DE` 요청에서만이다.
- 문장 첫머리의 수와 약어는 소문자로 나온다(`Lt.` laut).
- 오스트리아·스위스 표기 차이는 다루지 않는다.
