# 이탈리아어 팩 (it-IT)

상태: **개발** (2026-12-29, 유럽어 3단계). 읽기 규칙은 [it-reading](european/it-reading.ko.md)을 따른다.
**실제 원어민 검수와 음성 청취 확인은 아직 받지 않았다.**

## 1. 구성

| 위치 | 맡은 일 |
|---|---|
| `src/european/` | 쓰인 형태 읽기 (es, pt와 공통, [스페인어 팩](spanish-pack.ko.md) 1절) |
| `languages/it-IT/pack.c` | 이탈리아어 문법: 붙여 쓰는 기수와 모음 탈락, 서수, 분수, 시각 |
| `resources/languages/it-IT/rules/` | 낱말 표 전체 |

이번에 공통 코드에 더한 선택 항목(`ttf_european_t.options`)은 다음과 같다. es, pt는 켜지 않는다.

| 선택 항목 | 켜는 것 |
|---|---|
| `EU_SOUND_ARTICLES` | 뒤에 오는 소리에 따른 관사(un, uno, una, un')와 단위 앞 al, all', alla |
| `EU_BARE_DATES` | 날짜에 전치사를 넣지 않음 (`9 novembre 2025`) |
| `EU_FROM_TO` | 범위를 da…a, dal…al, dalle…alle로 읽음 |
| `EU_ITALY_NUMBERS` | 이탈리아 전화번호, `h24` |
| `EU_ORDINAL_SIGN` | `°`를 먼저 서수로 봄. 왕 이름의 로마 숫자는 서수 |

## 2. 읽기 정책

- **기수:** 한 낱말로 붙여 쓴다(`14.728` quattordicimilasettecentoventotto). 3으로 끝나면 `ventitré`처럼 악센트를 붙인다.
- **1:** 명사 앞에서 관사가 된다(`1 yogurt` uno yogurt, `1 arancia` un'arancia). 다른 수는 성 변화가 없다.
- **금액:** `14,50 €` quattordici euro e cinquanta. 센트가 10 미만이거나 유로가 0이면 centesimi를 말한다.
- **날짜:** 1일은 primo. 기간은 `12-23 dicembre` dal dodici al ventitré dicembre.
- **시각:** 24시간제 그대로(`13:00` tredici, `1:30` l'una e trenta). `8.45`는 시각 단서가 있을 때만.
- **범위:** `10-15 giorni` da dieci a quindici. 관사가 앞에 있으면 dieci quindici.
- **`°`:** 온도·각도 단서가 있으면 gradi, 아니면 서수.
- **로마 숫자:** 왕, 교황, 세기는 서수. 영화 제목은 기수(`Rocky IV` quattro).
- **전화:** 한 자리씩. 세 자리 긴급 번호는 수로 읽는다(`112` centododici).

## 3. 문장 라우팅

- **자기 요청:** 영어·베트남어로 뚜렷한 문장, 다른 문자의 문장만 빼고 읽는다. 스페인어·포르투갈어 문장은 그 언어의
  근거가 기능어 하나만큼(3점) 앞설 때만 넘긴다.
- **다른 요청:** 근거가 뚜렷한 문장만 넘어온다(`clear_sentence`). 어미만 비슷하고 표에 있는 낱말이 하나도 없으면
  넘기지 않는다(학명 `Limacina helicina`). 이 조건은 es, pt에도 적용된다.
- 한국어·영어 요청에서 낱말이 적은 줄은 넘어오지 않는다. 이탈리아어 글은 `it-IT`로 요청하는 것이 좋다.

## 4. 알려진 한계

- `{@ordinal}`은 남성형이다.
- `12,5k`, `2,3M`처럼 붙여 쓴 줄임 단위는 읽지 않는다.
- 이탈리아어 낱말이 없는 줄(`Final Fantasy VII`, `x ≥ 5 e y ≠ 3`)은 it-IT 요청에서도 스페인어로 판정될 수 있다.
- `Sabato 1`처럼 달 이름이 없는 1일은 uno로 읽는다.
