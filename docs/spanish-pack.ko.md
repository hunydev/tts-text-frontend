# 스페인어 팩 (es-ES)

상태: **개발** (2026-12-28, 유럽어 1단계). 읽기 규칙은 [es-reading](european/es-reading.ko.md)을 따른다. 스페인
본토 스페인어 기준이다. **실제 원어민 검수와 음성 청취 확인은 아직 받지 않았다.**

## 1. 구성

| 위치 | 맡은 일 |
|---|---|
| `src/european/scan.c` | 숫자, 낱말, 로마 숫자, 명사 성 찾기 (언어 공통) |
| `src/european/forms.c` | 쓰인 형태 읽기: 날짜, 시각, 금액, 단위, 범위, 분수, 서수, 전화, 코드, 약어, 수식, 주소 (언어 공통) |
| `src/european/say.c` | 읽은 항목을 말로 바꾸기, 제어 구문, 리소스 검사 (언어 공통) |
| `languages/es-ES/pack.c` | 스페인어 문법만: 기수, 서수, 분수, 시각, `y`→`e` |
| `resources/languages/es-ES/rules/` | 낱말 표 (수, 달, 단위, 통화, 약어, 명사 성, 단서) |

pt, it, fr은 `ttf_european_t`(기수, 서수, 분수, 시각 함수와 태그)를 채우고 같은 종류의 표(`eu_*`)를 만들면 형태
읽기를 물려받는다.

## 2. 읽기 정책

- **성 일치:** 세는 명사의 성을 따른다(`201 libras` doscientas una libras, `21 discos` veintiún discos). 명사는
  `eu_gender`, 없으면 끝 글자(`eu_gender_ending`)로 정한다. 명사가 없으면 uno다.
- **금액:** `14,50 €` catorce euros con cincuenta, `0,75 €` setenta y cinco céntimos, `95 €/mes` al mes.
- **소수:** `7,25` siete coma veinticinco, `0,05` cero coma cero cinco. 세 자리부터는 원문대로 한 자리씩 읽을 수 있다.
- **날짜:** 일/월/년 순서. 1일은 `1` uno, `1.º` primero. 연도 없는 `30/6`은 날짜, `24/7`은 veinticuatro siete.
- **시각:** 12시까지는 `y cuarto`, `y media`, 13시부터는 24시간제(`18:40` dieciocho cuarenta). `p. m.`은 7시까지
  de la tarde, 9시부터 de la noche.
- **로마 숫자:** 왕과 교황은 10까지 서수(Carlos III tercero), 그 위는 기수(Alfonso XIII trece). 행사 앞은 서수(III edición).
- **약어:** `eu_abbr`. 마침표에서 문장이 끊기지 않아야 하는 약어는 `boundary_period`에 넣는다.
- **기호:** CLDR 스페인어 이름(`resources/unicode-fallback/es.*`), 일부는 `speech_symbol`로 바꾼다(♥ corazón).

## 3. 문장 라우팅

- **es-ES 요청:** 영어나 베트남어로 뚜렷한 문장, 다른 문자의 문장만 빼고 이 팩이 읽는다.
- **다른 요청:** 스페인어로 판정되고 **근거가 뚜렷할 때만** 넘어온다(`clear_sentence`, `src/core/normalize.c`).
  영어가 모르는 스페인어 낱말이 둘 이상이고, 이름을 포함한 낱말의 절반 이상이어야 한다. 영어 낱말이 섞이면
  기준이 더 높다. 영어 글의 인용(`Retrieved 9 Mar 2018`, `Van den Heuvel 1994`, `Rosa Delgado Marín (2009)`)을
  영어로 남기기 위해서다.
- 그래서 한국어·영어 요청에서는 `Banda salarial: 28.000 €`처럼 낱말이 적은 줄이 넘어오지 않는다. 스페인어 글은
  `es-ES`로 요청하는 것이 좋다.

## 4. 알려진 한계

- `{@ordinal}`은 앞뒤 명사를 모르므로 남성형이다(`[[3]]{@ordinal} piso` tercero piso). `3.er piso`로 쓰면 된다.
- 성을 모르는 명사는 끝 글자로 정한다. 불규칙한 명사는 `eu_gender`에 넣는다.
- 중남미 읽기(통화, 시각 관습)는 `$`의 나라 단서 외에는 다루지 않는다.

## 5. 측정 (2026-12-29)

코드 고정 커밋 941f556, quick CI 통과(110 + 314) 뒤 held-out을 처음 열었다. 세트는 로컬에만 있다.

| 세트 | es-ES 요청 | ko-KR, en-US 요청 |
|---|---|---|
| dev 300문장 (개발에 씀) | 375/375 스팬, 100% | 371/375, 98.9% |
| held-out 200문장, 첫 실행 | **226/240 스팬, 94.2%** (문장 93.0%) | 217/240, 90.4% (문장 89.0%) |

- **한국어 벤치마크** +0/−0, **소유자 세트** 일곱 언어 출력 변화 0건, 문장 언어 held-out 98.0%/98.1% 그대로.
- **영어 벤치마크** 19,208문장 중 8문장이 바뀌었고 **5문장을 잃었다.** 여덟 문장 모두 영어 자료에 섞인 스페인어 문장이다.
  정답은 그 안의 수를 영어로 읽게 적혀 있다(연도를 two thousand nine으로). 영어 문장에서 잃은 것은 없다.
  소유자 결정(2026-12-29): 영어 요청 속 스페인어 문장도 스페인어로 읽고, 이 5문장은 예외로 인정한다.
- 작성과 검토는 서로 다른 에이전트가 했다. dev와 held-out의 작성자가 같아 다른 출처의 글에서는 더 낮을 수 있다.
