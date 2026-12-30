# 포르투갈어 팩 (pt-BR, pt-PT)

상태: **개발** (2026-12-29, 유럽어 2단계). 읽기 규칙은 [pt-reading](european/pt-reading.ko.md)을 따른다.
**실제 원어민 검수와 음성 청취 확인은 아직 받지 않았다.**

## 1. 구성

| 위치 | 맡은 일 |
|---|---|
| `src/european/` | 쓰인 형태 읽기 (es와 공통, [스페인어 팩](spanish-pack.ko.md) 1절) |
| `languages/pt-BR/portuguese.c` | 포르투갈어 문법: 기수(`e` 넣기, 짧은·긴 자릿수), 서수, 분수, 시각 (두 팩 공통) |
| `languages/pt-BR/pack.c`, `languages/pt-PT/pack.c` | 태그와 선택 항목(`EU_*`)만 |
| `resources/languages/pt-BR/rules/` | 낱말 표 전체 |
| `resources/languages/pt-PT/rules/` | pt-BR과 다른 행만. 없는 행은 pt-BR에서 가져온다(`ttf_european_t.base`) |

새 형태는 `ttf_european_t.options`로 켠다. it, fr은 필요한 것만 고르면 된다.

| 선택 항목 | 켜는 것 |
|---|---|
| `EU_CENTS_SAID` | 센트 이름을 끝까지 말함 |
| `EU_FIRST_ORDINAL` | 매월 1일을 서수로 (pt-BR) |
| `EU_DECIMAL_AGREES` | 소수의 정수부 성 일치, 생략된 명사의 성, 백만 뒤 `de` |
| `EU_HOUR_LETTER`, `EU_WEEKDAY_ORDINAL`, `EU_MONTH_YEAR` | `1h40`, `2ª a 6ª`, `05/2028` |
| `EU_BRAZIL_NUMBERS`, `EU_PORTUGAL_NUMBERS` | 나라별 전화, 우편번호, 번호판 |
| `EU_STRICT_SYLLABLES` | 낱말처럼 읽는 약자의 기준을 좁힘 |

## 2. 읽기 정책

- **성 일치:** 세는 명사의 성을 따른다(`200 vagas` duzentas vagas). 앞에서 센 명사가 생략되어도 따른다.
- **`e`:** 천 단위 뒤는 마지막 묶음이 100 미만이거나 100의 배수일 때만(`1.500` mil e quinhentos, `1.234` mil duzentos e trinta e quatro).
- **금액:** 센트까지 말한다(`R$ 14,50` quatorze reais e cinquenta centavos). `R$ 3 mi` três milhões de reais.
- **날짜:** pt-BR 1일은 primeiro, pt-PT는 um. `05/2028` maio de dois mil e vinte e oito.
- **시각:** 쓰인 숫자 그대로 24시간제. 정시는 horas를 말하고, 분이 있으면 `8h15` oito e quinze.
- **전화:** 한 자리씩. pt-BR는 6을 meia로 읽고, 지역 번호는 수로 읽는다.
- **법 조항:** 1~9조는 서수, 10조부터 기수.
- **로마 숫자:** 왕과 세기는 10까지 서수, 명사 앞은 언제나 서수(`XV Bienal` décima quinta).

## 3. 문장 라우팅

- **자기 요청:** 영어·베트남어로 뚜렷한 문장, 다른 문자의 문장만 빼고 읽는다. 스페인어 문장은 스페인어 근거가
  포르투갈어보다 기능어 하나만큼(3점) 앞설 때만 es-ES로 넘긴다. es-ES 요청 속 포르투갈어도 같다.
- **다른 요청:** 근거가 뚜렷한 문장만 넘어오고(`clear_sentence`), **pt-BR로 읽는다.** pt-PT로 읽으려면
  `pt-PT`로 요청해야 한다. 글만 보고 두 변종을 가르지 않는다.
- 한국어·영어 요청에서 `Feijão preto 1 kg`처럼 낱말이 적은 줄은 넘어오지 않는다.

## 4. 알려진 한계

- `{@ordinal}`은 남성형이다.
- 제어 구문은 pt-BR과 pt-PT가 같다. pt-PT는 2026-12-30까지 `{@date}`, `{@currency}` 등 11개를 거절했다(계약 euro_controls_v193).
- 성을 모르는 명사는 끝 글자로 정한다. 불규칙한 명사는 `eu_gender`에 넣는다.
- 문맥으로만 성을 아는 말(`3 enfermeiras e 2 auxiliares`)은 남성으로 읽는다.
- 붙여 쓴 계정 이름(`@ateliedalu`)은 낱말로 나누지 않는다.

## 5. 측정 (2026-12-29)

코드 고정 커밋 81b5459, quick CI 통과(110 + 315) 뒤 held-out을 처음 열었다. 세트는 로컬에만 있다. 점수는 스팬 기준이다.

| 세트 | 자기 언어 요청 | ko-KR, en-US 요청 |
|---|---|---|
| pt-BR dev 200문장 (개발에 씀) | 245/246, 99.6% | 242/246, 98.4% |
| pt-BR held-out 135문장, 첫 실행 | **161/162, 99.4%** (문장 99.3%) | 157/162, 96.9% (문장 97.0%) |
| pt-PT dev 200문장 (개발에 씀) | 238/239, 99.6% | (pt-BR로 읽으므로 재지 않음) |
| pt-PT held-out 165문장, 첫 실행 | **188/193, 97.4%** (문장 97.0%) | |

- pt-PT 세트는 0단계 pt 세트의 PT 문장(dev 100, held-out 65)과 새로 만든 차이 세트(dev 100, held-out 100)를 합친 것이다.
- **한국어 벤치마크** +0/−0, **소유자 세트** 일곱 언어 출력 변화 0건, 문장 언어 held-out 98.0%/98.1% 그대로, es dev 375/375.
- **영어 벤치마크** 19,208문장에서 잃은 문장은 6개다. 5개는 1단계에서 예외로 인정한 스페인어 문장이고, 새로 잃은 1개는
  포르투갈어 논문 제목(`" Estudo da variacao de Mabuya punctata … "`)이다. 영어 문장에서 잃은 것은 없다.
- 작성과 검토는 서로 다른 에이전트가 했다. dev와 held-out의 작성자가 같고 규칙 문서도 함께 쓰므로, 다른 출처의 글에서는
  이보다 낮을 수 있다.
