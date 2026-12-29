# 프랑스어 팩 (fr-FR)

상태: **개발** (2026-12-29, 유럽어 4단계). 읽기 규칙은 [fr-reading](european/fr-reading.ko.md)을 따른다.
**실제 원어민 검수와 음성 청취 확인은 아직 받지 않았다.**

## 1. 구성

| 위치 | 맡은 일 |
|---|---|
| `src/european/` | 쓰인 형태 읽기 (es, pt, it와 공통, [스페인어 팩](spanish-pack.ko.md) 1절) |
| `languages/fr-FR/pack.c` | 프랑스어 문법: 70·80·90대 기수, 서수, 분수, 시각 |
| `resources/languages/fr-FR/rules/` | 낱말 표 전체 |

이번에 공통 코드에 더한 선택 항목(`ttf_european_t.options`)은 다음과 같다. es, pt, it은 켜지 않는다.

| 선택 항목 | 켜는 것 |
|---|---|
| `EU_BELOW_TWO` | 2 미만의 수 뒤 명사는 단수 (`1,5 l` litre, `0 €` euro) |
| `EU_ELIDES` | de/d' 선택, 복수 명사 `-s`·`-x`, 프랑스어 표기 습관(`p. 100`, `- de 12 ans`, `€/m²/mois`) |
| `EU_FRANCE_NUMBERS` | 두 자리씩 읽는 전화번호, 코드 묶음, 법령·번호판, `17/20`, `1m80` |

일치 표시 `r`(rank)은 쪽·연대·연도처럼 순서를 나타내는 수다. `quatre-vingt`, `deux cent`에 s를 붙이지 않는다.

## 2. 읽기 정책

- **기수:** 프랑스 표준(soixante-dix, quatre-vingts, quatre-vingt-dix). 1로 끝나는 수는 명사 성을 따른다(`21 chaises` vingt et une).
- **금액:** `14,90 €` quatorze euros quatre-vingt-dix. 유로가 0이면 centimes를 말한다.
- **날짜:** 1일만 premier. 기간은 `du 28/02 au 03/03`처럼 쓰인 전치사를 그대로 둔다.
- **시각:** 24시간제 그대로(`13:30` treize heures trente).
- **전화:** 두 자리씩, 홀수면 첫 자리를 따로. `0 800 236 114`는 zéro huit cents.
- **코드:** 네 자리는 두 자리씩, 여섯 자리는 세 자리씩, 띄어 쓴 것은 묶음대로. 법령의 하이픈은 tiret로 읽는다.
- **분수:** `1/2 citron` un demi-citron, `1/4 de finale` quart de finale. 점수(`17/20`)와 쪽(`12/30`)은 sur.
- **로마 숫자:** 왕·교황은 기수(1만 premier), 세기는 서수. `Malcolm X`는 그대로 둔다.
- **길이:** 소수 두 자리 미터는 `1,81 m` un mètre quatre-vingt-un.
- **크기:** `30 x 20 cm` trente par vingt, `4 x 100 m` quatre fois cent.

## 3. 문장 라우팅

- 자기 요청과 다른 요청의 규칙은 [이탈리아어 팩](italian-pack.ko.md) 3절과 같다.
- 자음 한 글자는 아포스트로피와 붙을 때만 낱말로 본다. `1,82 m`, `s/ glúten`이 프랑스어 근거가 되던 것을 막는다.
- 한국어·영어 요청에서 낱말이 적은 줄은 넘어오지 않는다. 프랑스어 글은 `fr-FR`로 요청하는 것이 좋다.

## 4. 알려진 한계

- `{@ordinal}`은 남성형이다.
- `de 1,5`를 `d'un virgule cinq`로 줄이지 않는다.
- 벨기에·스위스식 수(septante, nonante)는 없다.
- `le no 5 de Chanel`처럼 낱말이 적고 `no`가 든 줄은 스페인어로 판정될 수 있다. `n° 5`로 쓰면 괜찮다.
- 문장 첫머리의 약어와 수는 소문자로 나온다(`M.` monsieur).
