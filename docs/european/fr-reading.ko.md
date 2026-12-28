# 프랑스어(fr-FR) 읽기 규칙

기준은 프랑스 표준 프랑스어이고, 중립적인 뉴스 낭독 목소리입니다. 표기 -> 읽기 순서로 적었습니다.
"허용"은 원어민이 받아들이는 다른 읽기, "선호"는 뉴스 낭독에서 먼저 고를 읽기입니다.
평가 세트(dev.tsv, heldout.tsv)의 읽기도 이 문서를 따릅니다.

## 0. 표기 약속 (채점할 때 같게 볼 것)
- 숫자 철자는 전통 표기를 씁니다. 100 미만만 하이픈으로 잇고, `et` 앞뒤와 100 이상은 띄어 씁니다: `vingt et un`, `deux cent trente-quatre`.
- 1990년 개정 철자는 모두 하이픈으로 잇습니다: `vingt-et-un`, `deux-cent-trente-quatre`. 소리가 같으므로 하이픈과 공백은 같은 것으로 채점합니다.
- 소리가 같은 철자 차이는 오류가 아닙니다: `mille`/`mil`(연도), `quatre-vingts`/`quatre-vingt`, `cents`/`cent`, `kilomètre`/`kilomètres`. 단, 뒤에 모음이 오면 연음 때문에 소리가 달라집니다(12절).
- 글자 이름은 풀어 적었습니다(`bé`, `effe`). 엔진이 대문자 `B`, `F`로 남겨도 음성 엔진이 글자 이름으로 읽으면 같은 읽기입니다.
- SNCF, TGV, TVA처럼 글자만 있는 약어는 평가 구간 밖에 두었습니다.

## 1. 기수
### 1.1 0~99
- 0~16은 각각 고유한 낱말입니다: zéro, un, deux, trois, quatre, cinq, six, sept, huit, neuf, dix, onze, douze, treize, quatorze, quinze, seize.
- 17~19는 dix-sept, dix-huit, dix-neuf.
- 20, 30, 40, 50, 60: vingt, trente, quarante, cinquante, soixante.
- 21, 31, 41, 51, 61은 `et un`이고 하이픈이 없습니다: 21 -> vingt et un, 61 -> soixante et un.
- 70~79는 60 + 10~19: 70 -> soixante-dix, 71 -> **soixante et onze**, 72 -> soixante-douze, 77 -> soixante-dix-sept, 79 -> soixante-dix-neuf.
- 80~99는 4 x 20: 80 -> **quatre-vingts**(s 있음), 81 -> **quatre-vingt-un**(et 없음, s 없음), 90 -> quatre-vingt-dix, 91 -> **quatre-vingt-onze**(et 없음), 99 -> quatre-vingt-dix-neuf.
- 벨기에와 스위스 변이: 70 septante, 90 nonante(두 나라 공통), 80 huitante(스위스 일부 주). 71 septante et un, 91 nonante et un. fr-FR 출력에는 쓰지 않으며 평가 세트에서도 정답이 아닙니다.
### 1.2 100 이상
- 100 -> cent, 1000 -> mille. 앞에 `un`을 붙이지 않습니다: 100 -> cent (X un cent), 1 000 -> mille (X un mille).
- 101 -> cent un, 111 -> cent onze, 121 -> cent vingt et un. cent 뒤에는 `et`가 없습니다.
- `cents`의 s는 200~900이 정확히 끝날 때만 붙습니다: 200 -> deux cents, 201 -> deux cent un, 580 -> cinq cent quatre-vingts.
- `mille`은 절대 변하지 않습니다: 3 000 -> trois mille.
- mille 앞에서는 vingts와 cents의 s가 빠집니다: 80 000 -> quatre-vingt mille, 300 000 -> trois cent mille.
- million, milliard는 명사라서 s가 남고 자신도 복수가 됩니다: 80 000 000 -> quatre-vingts millions, 200 millions -> deux cents millions, 2 000 000 -> deux millions.
- million, milliard 바로 뒤에 명사가 오면 `de`가 필요합니다: 2 000 000 habitants -> deux millions **d'**habitants. 뒤에 숫자가 더 있으면 없습니다: 2 300 000 habitants -> deux millions trois cent mille habitants.
- 원문에 `de`가 없으면(2 000 000 €) 시스템이 넣어야 합니다: deux millions d'euros.
- 긴 척도(échelle longue)를 씁니다: 10^6 million, 10^9 milliard, 10^12 billion(= mille milliards), 10^15 billiard, 10^18 trillion. 영어 billion은 milliard입니다.
- 10^12의 선호는 뉴스에서 mille milliards. billion도 허용하지만 드뭅니다.
- 1 100~1 900은 onze cents, douze cents처럼도 읽지만 연도 밖에서 살아 있는 것은 1 100~1 699의 어림수(50 단위로 끝나는 수)입니다: 1 100 € -> mille cent euros / onze cents euros, le 1 500 m -> le quinze cents mètres(종목 이름은 이쪽이 선호). 그 밖의 선호는 mille deux cents. 평가 세트는 연도(1100~1999), 법 조문 번호, 이 어림수에서만 백 단위 읽기를 허용하고, 1 380 habitants 같은 정확한 수량과 1 700 이상의 수량은 mille 형만 받습니다.
### 1.3 성 일치
- 성에 따라 변하는 것은 `un`뿐입니다. 1로 끝나는 수(11, 71, 91 제외)가 여성 명사를 세면 `une`: 21 chaises -> vingt et une chaises, 81 voix -> quatre-vingt-une voix, 101 pages -> cent une pages.
- 11, 71, 91은 onze로 끝나므로 변하지 않습니다: 71 personnes -> soixante et onze personnes.
- 번호로 쓰이면(명사 뒤) 변하지 않습니다: page 21 -> page vingt et un, ligne 1 -> ligne un, la une(신문 1면)는 굳은 표현.
- mille 앞의 21은 un이 기본입니다: 21 000 tonnes -> vingt et un mille tonnes. vingt et une mille도 허용합니다.
- 여성 단위와 시간도 일치합니다: 1 h -> une heure, 21 h -> vingt et une heures, 31 tonnes -> trente et une tonnes, 41 livres sterling -> quarante et une livres.
- 1 001 -> mille un. 작품 이름 Les Mille et Une Nuits와 관용적인 "많은" 뜻에서만 mille et un(e).
### 1.4 서수로 쓰인 vingt, cent
- 번호, 쪽, 연도, 연대에서는 s가 없습니다: page 80 -> page quatre-vingt, page 200 -> page deux cent, l'an 1900 -> l'an mille neuf cent, les années 80 -> les années quatre-vingt.
- 소리는 같으므로 채점에서는 같게 봅니다.

## 2. 서수
- 만드는 법: 기수 + ième. 끝의 e는 빠집니다: quatre -> quatrième, onze -> onzième, mille -> millième.
- 불규칙: 5e -> cinquième(u 추가), 9e -> neuvième(f가 v로), 21e -> vingt et unième(premier를 쓰지 않음), 71e -> soixante et onzième, 80e -> quatre-vingtième, 81e -> quatre-vingt-unième, 100e -> centième, 101e -> cent unième, 200e -> deux centième.
- 1은 성과 수에 따라 바뀝니다: 1er premier, 1re/1ère première, 1ers premiers, 1res/1ères premières.
- 2는 2e/2ème -> deuxième, 2nd -> second, 2d -> second, 2de/2nde -> seconde. 표기가 읽기를 정합니다.
  - 2e를 second로 읽는 사람도 있지만 평가 세트는 deuxième만 받습니다. "두 개뿐이면 second"는 문체 권고일 뿐이고, second를 원하는 글쓴이는 2d, 2nd로 씁니다.
  - 고등학교 학년 2de/2nde -> seconde: en 2de -> en seconde. 학년은 거꾸로 셉니다: 6e -> sixième, 3e -> troisième, 1re -> première, Tle -> terminale.
- 쓰는 표기: 3e(표준), 3ème, 3ième(둘 다 널리 쓰는 비표준), 3ᵉ, 3<sup>e</sup>, 1er, 1ᵉʳ, 1°(= primo), 2°(= secundo), 3°(= tertio).
- 복수: les 4es -> les quatrièmes, les 1ers -> les premiers.
- 날짜는 1일만 서수입니다: 1er mai -> premier mai, 2 mai -> deux mai. 숫자로 쓴 `1 mai`, `01/05`도 premier mai로 읽습니다.
- 군주와 교황은 1세만 서수입니다: François Ier -> François premier, François II -> François deux.
- 구(arrondissement), 공화국, 세기, 기념일, 군부대는 서수: Paris 11e -> Paris onzième, la Ve République -> la cinquième République, le 2e régiment -> le deuxième régiment.

## 3. 소수점과 천 단위
- 소수점은 쉼표이고 `virgule`로 읽습니다: 3,5 -> trois virgule cinq, 0,8 -> zéro virgule huit.
- 소수 부분은 한 수로 읽습니다: 13,75 -> treize virgule soixante-quinze (X sept cinq).
- 앞에 0이 있으면 0을 하나씩 읽고 나머지를 수로 읽습니다: 0,05 -> zéro virgule zéro cinq, 2,007 -> deux virgule zéro zéro sept. `x,5`를 `et demi`로 읽는 것(2,5 -> deux et demi)은 바꿔 말하기이므로 받지 않습니다: 2,5 -> deux virgule cinq.
- 소수 셋째 자리까지는 한 수가 선호이고 한 자리씩 읽기도 허용합니다: 0,125 -> zéro virgule cent vingt-cinq / zéro virgule un deux cinq.
- 넷째 자리부터는 한 자리씩 또는 두 자리씩 끊습니다: 3,1416 -> trois virgule quatorze seize / trois virgule un quatre un six.
- 천 단위는 공백, 좁은 공백(U+202F), 줄바꿈 없는 공백(U+00A0)이 표준입니다: 12 500, 1 234 567. 네 자리 수는 붙여 쓰는 일이 많습니다: 1500.
- 점은 옛 표기나 계산서, 신문 표에 남아 있습니다: 128.450 -> cent vingt-huit mille quatre cent cinquante.
- 어포스트로피는 스위스 표기입니다: 6'450 -> six mille quatre cent cinquante.
- 구별하는 법:
  | 모양 | 판단 | 예 |
  |---|---|---|
  | 1~3자리 + (공백+3자리)+ | 천 단위. 단, 전화, 우편번호, SIREN 앞이면 번호 | 45 300 -> quarante-cinq mille trois cents |
  | 숫자,숫자 | 소수. 영어식 1,250은 외국 자료에만 나오므로 기본은 소수 | 1,250 -> un virgule deux cent cinquante |
  | 숫자.3자리 (단위, 통화, 명사가 뒤에) | 천 단위 | 9.500 habitants -> neuf mille cinq cents habitants |
  | 숫자.1~2자리 (소프트웨어 이름, 절 번호 앞뒤) | 버전, 절: `point` | iOS 17.5 -> dix-sept point cinq |
  | 점이 둘이고 dd.mm.yyyy 범위 | 날짜 | 05.11.2026 -> cinq novembre deux mille vingt-six |
  | 점이 둘이고 범위 밖 | 버전 | 2.4.1 -> deux point quatre point un |
  | 숫자:2자리 | 시각. 점수나 비율, 성경 구절이면 다름 | 20:45 -> vingt heures quarante-cinq |
- 공백 천 단위와 나란한 두 수를 구별해야 합니다. 뒤가 세 자리가 아니면 두 수입니다: `les 24 25 et 26 mai`.

## 4. 날짜, 연도, 세기
- 순서는 일-월-년이고 월은 이름으로 읽습니다: 12/03/2025 -> douze mars deux mille vingt-cinq. mm/dd로 읽으면 안 됩니다.
- 앞의 0은 읽지 않습니다: 05/09 -> cinq septembre. 서류를 불러 줄 때 `zéro cinq zéro neuf`라고도 하고 대화에서 월을 수로 말하기도 하지만(le douze sept) 낭독에서는 월 이름만 씁니다. 평가 세트에서도 받지 않습니다.
- ISO 표기도 일-월-년으로 바꿉니다: 2025-07-21 -> vingt et un juillet deux mille vingt-cinq.
- 두 자리 연도: 12/07/98 -> douze juillet mille neuf cent quatre-vingt-dix-huit(선호) / douze juillet quatre-vingt-dix-huit.
- 2000년 이후: deux mille (X deux mille et), 2001 -> deux mille un, 2024 -> deux mille vingt-quatre. vingt vingt-quatre는 영어식이라 쓰지 않습니다.
- 1100~1999: mille neuf cent ... 과 dix-neuf cent ... 둘 다 허용합니다. 요즘 뉴스는 mille이 약간 많습니다: 1789 -> mille sept cent quatre-vingt-neuf / dix-sept cent quatre-vingt-neuf.
- 1000~1099: mille 형만 씁니다: 1066 -> mille soixante-six.
- 1900 -> mille neuf cent / dix-neuf cent. 1905 -> mille neuf cent cinq (X zéro cinq).
- 줄인 연도: Mai 68 -> mai soixante-huit, la guerre de 14-18 -> la guerre de quatorze dix-huit, '98 -> quatre-vingt-dix-huit.
- 연대: les années 80 -> les années quatre-vingt, les années 1960 -> les années mille neuf cent soixante / dix-neuf cent soixante. années 2010 -> années deux mille dix. 영어의 `80s`에 해당하는 꼴은 없습니다.
- 세기는 로마 숫자 + 서수: XIXe siècle -> dix-neuvième siècle, Ier siècle -> premier siècle, XXIe -> vingt et unième. mi-XIXe -> mi-dix-neuvième.
- av. J.-C. -> avant Jésus-Christ, apr. J.-C. / ap. J.-C. -> après Jésus-Christ, av. n. è. -> avant notre ère.
- 월 약어: janv., févr., avr., juil., sept., oct., nov., déc. (mars, mai, juin, août는 보통 그대로). juil.과 juin을 혼동하지 않습니다.
- 요일 약어: lun., mar., mer., jeu., ven./vend., sam., dim. `mar.`는 mardi와 mars가 겹칩니다. 뒤에 날 숫자가 오면 mardi, 숫자 뒤에 오면 mars: mar. 4 -> mardi quatre, 4 mar. -> quatre mars.
- 날짜 앞 관사는 줄지 않습니다: le 8 mai -> le huit mai, le 11 juin -> le onze juin (X l'onze).
- 범위: du 3 au 17 mai -> du trois au dix-sept mai, 1870-1871 -> mille huit cent soixante-dix (à) mille huit cent soixante et onze, saison 2023-2024 -> deux mille vingt-trois deux mille vingt-quatre / deux mille vingt-trois vingt-quatre.

## 5. 시각과 길이
- 쓰는 표기: 14h30, 14 h 30, 14H30, 14:30, 14h, 14 h 00, 9 h, 14.30(드묾, 스위스). 모두 `heure(s)`로 읽습니다.
- 14h30 -> quatorze heures trente. 9h -> neuf heures. 1h -> **une heure**. 21h -> **vingt et une heures**.
- 분이 00이면 읽지 않습니다: 13h00 -> treize heures.
- 분이 01~09이면 0을 빼는 것이 선호, 0을 넣는 것도 허용합니다: 7h05 -> sept heures cinq / sept heures zéro cinq.
- 12시간 표현은 1~12시에만 붙입니다: 8h15 -> huit heures quinze / huit heures et quart, 8h30 -> huit heures trente / huit heures et demie, 8h45 -> huit heures quarante-cinq / neuf heures moins le quart. 14h30을 quatorze heures et demie라고 하는 것은 받지 않습니다. 원문의 시를 바꾸는 moins vingt, moins dix(2h40 -> trois heures moins vingt)도 받지 않습니다.
- 12h -> douze heures / midi. 12h30 -> douze heures trente / midi trente / midi et demi(e). 12h15 -> douze heures quinze / midi quinze / midi et quart.
- 0h -> zéro heure / minuit. 0h42 -> zéro heure quarante-deux / minuit quarante-deux. zéro 뒤의 heure는 단수입니다.
- 분은 여성(minute)이라 원칙은 une이지만 시각에서는 둘 다 들립니다: 10h21 -> dix heures vingt et une(문법) / dix heures vingt et un(흔함).
- 길이: 1h52 -> une heure cinquante-deux (minutes). 45 min -> quarante-cinq minutes. 1 h 28 min 40 s -> une heure vingt-huit minutes (et) quarante secondes / une heure vingt-huit minutes quarante.
- 운동 기록: 3'26'' -> trois minutes vingt-six (secondes). 10,08 s, 10''08 -> dix secondes zéro huit / dix secondes huit centièmes / dix virgule zéro huit secondes. dix secondes huit는 10,8초로 들리므로 틀립니다.
- 48h는 시각이 아니라 길이입니다: sous 48h -> sous quarante-huit heures.
- 24h/24 -> vingt-quatre heures sur vingt-quatre, 7j/7 -> sept jours sur sept.
- 범위: 9h-12h -> neuf heures (à) douze heures / neuf heures (à) midi. de 9h à 12h는 원문의 de, à를 그대로 씁니다.

## 6. 돈
- 기호는 뒤에 오고 앞에 공백이 있습니다: 25 €. 앞에 온 기호(€25, £85, $12)와 코드(EUR 129)도 금액 뒤에 읽습니다: £85 -> quatre-vingt-cinq livres (sterling).
- euro의 복수: 0과 1.x는 단수, 2부터 복수: 1 € -> un euro, 1,30 € -> un euro trente, 0,50 €은 아래 참고.
- 두 자리 소수: 14,90 € -> quatorze euros quatre-vingt-dix(선호) / quatorze euros quatre-vingt-dix centimes / quatorze euros et quatre-vingt-dix centimes. `virgule`로 읽는 것(quatre-vingt-deux virgule quarante-cinq dollars)은 시세와 단가에서만 자연스럽고 평가 세트도 거기서만 허용합니다. 가게 가격, 월급, 요금에는 쓰지 않습니다.
- 센트가 01~09: 17,08 € -> dix-sept euros zéro huit / dix-sept euros huit / dix-sept euros (et) huit centimes.
- 0,xx €: 0,50 € -> cinquante centimes (d'euro) / zéro euro cinquante (centimes). 단가도 같습니다: 0,25 €/kWh -> vingt-cinq centimes le kilowattheure / zéro euro vingt-cinq le kilowattheure / zéro virgule vingt-cinq euro le kilowattheure.
- 소수가 00이면 읽지 않습니다: 25,00 € -> vingt-cinq euros.
- 가게 표기: 5€50 -> cinq euros cinquante, 1€20 -> un euro vingt.
- 큰 단위: 3,2 M€ -> trois virgule deux millions d'euros, 1,5 Md€ / 1,5 Mds€ -> un virgule cinq **milliard** d'euros(2 미만은 단수), 38 k€ -> trente-huit mille euros(뉴스 선호) / trente-huit ka euros, kiloeuros(회사 구어).
- million(s), milliard(s) + 통화에는 항상 `de`가 필요하고 모음 앞에서 `d'`: 45 M$ -> quarante-cinq millions de dollars.
- 외국 통화: $ dollar(s), 센트는 cent(s) [sɛnt]; £ livre(s) (sterling), 하위 단위 pence; ¥ yen(s); CHF franc(s) suisse(s); CAD dollar canadien; F, FF franc(s); FCFA franc(s) CFA.
- livre는 여성입니다: £21 -> vingt et une livres. 나머지는 남성.
- 단가: 9 €/kg -> neuf euros le kilo / du kilo / par kilo, 500 €/mois -> cinq cents euros par mois, 12 €/h -> douze euros de l'heure / par heure, 3 850 €/m² -> trois mille huit cent cinquante euros le mètre carré / du / par.
- 10 € 앞의 연음: dix euros [z], deux cents euros [z].

## 7. 퍼센트, 부호, 분수, 수식
- % -> pour cent, ‰ -> pour mille, p. 100(퀘벡) -> pour cent. 12,5 % -> douze virgule cinq pour cent.
- 80 % -> quatre-vingts pour cent(s 있음), 200 % -> deux cents pour cent.
- "퍼센트 포인트"는 point(s): +2 pts -> plus deux points.
- 부호: -12 -> moins douze, +14 -> plus quatorze, ±2 -> plus ou moins deux. U+2212(−), 하이픈, 긴 줄표(–)가 모두 음수 표시로 쓰입니다. 할인: -30 % -> moins trente pour cent.
- 앞에 숫자가 붙은 하이픈은 부호가 아니라 범위입니다: 10-15 % -> dix à quinze pour cent.
- ~ , ≈ -> environ. < -> inférieur à / moins de, > -> supérieur à / plus de, ≤ -> inférieur ou égal à, ≥ -> supérieur ou égal à.
- 분수: 1/2 -> un demi, 1/3 -> un tiers, 2/3 -> deux tiers, 1/4 -> un quart, 3/4 -> trois quarts, 그 밖은 서수: 3/5 -> trois cinquièmes, 5/12 -> cinq douzièmes, 1/10 -> un dixième.
- 1/2 + 명사 -> demi는 변하지 않고 앞의 관사가 일치합니다: 1/2 baguette -> une demi-baguette, 1/2 litre -> un demi-litre. demi는 명사와 하이픈으로 이어지므로 평가 구간에 명사도 넣습니다. 1 1/2 heure -> une heure et demie.
- 1/4 de litre -> un quart de litre, 1/4 h -> un quart d'heure.
- 점수와 비율은 `sur`: 17/20 -> dix-sept sur vingt, 1 Français sur 5 -> un Français sur cinq. 분모가 5, 10, 20, 100이고 note, avis, contrôle 같은 말이 있으면 점수입니다.
- 박자: 3/4 -> trois quatre, 6/8 -> six huit (mesure à, 음악 문맥).
- 축척: au 1/25 000 -> au vingt-cinq millième(선호) / au un vingt-cinq millième.
- 수식: + plus, − moins, × fois / multiplié par, ÷ 와 / divisé par, = égale(선호) / est égal à, 산수에서는 égalent / font도, x² -> ixe au carré / ixe carré, x³ -> ixe au cube, 2^10 -> deux puissance dix / deux à la puissance dix / deux exposant dix, √16 -> racine (carrée) de seize.
- 경기 점수: 3-1 -> trois à un(선호) / trois un. 테니스 6-4 -> six quatre(선호) / six à quatre. 단위가 붙은 수량 범위는 à가 필요합니다: 10-15 min -> dix à quinze minutes. 나이, 시각, 연도 범위는 빼도 됩니다: les 6-10 ans -> les six (à) dix ans.
- 비율: 1:2, 1/2 비율 -> un pour deux.

## 8. 단위
- 단위 명사는 2부터 복수이고 0과 1.x는 단수입니다(1,9 kg도 단수, 소리는 대개 같음). 1,5 km -> un virgule cinq **kilomètre**, 0,5 mg -> zéro virgule cinq milligramme, 2,3 bars -> deux virgule trois bars.
- 길이와 넓이: mm millimètre, cm centimètre, m mètre, km kilomètre, m² mètre carré(복수 mètres carrés), km² kilomètre carré, m³ mètre cube(복수 mètres cubes), ha hectare. m2, m3로 쓴 것도 같습니다.
- 무게와 부피: mg, g gramme, kg kilogramme / kilo(뉴스도 kilo 허용), t tonne(여성), q quintal; ml, cl centilitre, dl, l/L litre, hl.
- 속도: 90 km/h -> quatre-vingt-dix kilomètres à l'heure(선호) / kilomètres heure / kilomètres par heure. tr/min -> tours par minute / tours minute. m/s -> mètres par seconde.
- 연비: 4,8 L/100 km -> quatre virgule huit litres aux cent (kilomètres) / au cent (kilomètres) / pour cent kilomètres. aux와 au는 소리가 같습니다.
- 온도: 20 °C -> vingt degrés(선호) / vingt degrés Celsius. -5 °C -> moins cinq degrés. 0 °C -> zéro degré. 1 °C -> un degré.
- 전기와 데이터: W watt, kW kilowatt, kWh kilowattheure(복수 kilowattheures, 옛 꼴 kilowatts-heure), MW mégawatt, V volt, A ampère, dB décibel, Hz hertz; o octet, Ko/ko kilooctet, Mo mégaoctet, Go gigaoctet, To téraoctet(구어 mégas, gigas, téras도 허용), Mbit/s mégabits par seconde. 프랑스어 `o`는 octet이고 b는 bit입니다.
- 길이 표기: 1,75 m, 1 m 75, 1m75 -> un mètre soixante-quinze(선호). 1,75 m는 un virgule soixante-quinze mètre도 허용. 소수 두 자리 미터에만 적용합니다.
- 화면: 27" / 27 pouces -> vingt-sept pouces.
- `m`은 mètre, `min`은 minute 또는 minimum, `M`은 million 또는 monsieur입니다. 앞에 숫자가 있으면 단위, `min. 2 nuits`처럼 앞에 숫자가 없고 점이 있으면 minimum.

## 9. 전화, 번호, 우편번호, 번호판
- 국내 번호 10자리는 두 자리씩 다섯 묶음: 01 99 00 45 17 -> zéro un quatre-vingt-dix-neuf zéro zéro quarante-cinq dix-sept. 점, 하이픈, 붙여 쓰기도 같은 묶음입니다.
- 0으로 시작하는 묶음은 zéro + 숫자: 08 -> zéro huit. 00 -> zéro zéro(선호) / double zéro.
- 국제 번호: +33 6 39 98 12 80 -> plus trente-trois six trente-neuf quatre-vingt-dix-huit douze quatre-vingts. +33 (0)6의 0은 읽지 않는 것이 선호입니다. 0033 -> zéro zéro trente-trois.
- 특수 번호: 0 800 236 114 -> zéro huit cents deux cent trente-six cent quatorze, 3919 -> trente-neuf dix-neuf, 3639 -> trente-six trente-neuf, 118 712 -> cent dix-huit sept cent douze, 112 -> cent douze, 15 -> quinze, 17 -> dix-sept.
- 우편번호 5자리: 수로 읽거나 도 번호 2자리 + 3자리로 끊습니다: 35000 -> trente-cinq mille, 75011 -> soixante-quinze mille onze(선호) / soixante-quinze zéro onze, 69003 -> soixante-neuf mille trois / soixante-neuf zéro zéro trois. 01~09로 시작하면 0을 읽습니다: 06400 -> zéro six mille quatre cents / zéro six quatre cents / zéro six quatre zéro zéro. 다른 우편번호는 한 자리씩 읽지 않습니다.
- 주문, 문서 번호: 4자리는 2+2 또는 한 수, 5자리는 한 수 또는 2+3, 6자리는 3+3(선호) 또는 한 수, 그 이상은 원문 묶음대로 읽습니다. 모두 한 자리씩 읽기도 허용합니다(열차, 항공편은 제외). 앞의 0은 읽습니다.
- 인증 번호, 비밀번호: 한 자리씩 또는 원문 묶음대로: 603 218 -> six cent trois deux cent dix-huit / six zéro trois deux un huit. 천 단위 수(six cent trois mille ...)로는 읽지 않습니다.
- SIREN은 3+3+3: 812 407 365 -> huit cent douze quatre cent sept trois cent soixante-cinq.
- 법령: loi n° 78-17 -> loi numéro soixante-dix-huit (tiret) dix-sept, article L. 121-3 -> article elle cent vingt et un tiret trois(선호) / cent vingt et un trois. 1100~1999 조문은 백 단위 읽기도 흔합니다: article 1382 -> article mille trois cent quatre-vingt-deux / treize cent quatre-vingt-deux.
- 번호판: GK-482-ZT -> gé ka quatre cent quatre-vingt-deux zède té. 하이픈은 보통 읽지 않습니다.
- 도로: A7 -> a sept, N12 -> enne douze / nationale douze, D986 -> dé neuf cent quatre-vingt-six / départementale ...
- 항공편과 열차: AF1148 -> a effe onze quarante-huit(선호) / a effe mille cent quarante-huit.
- 주소: 12 bis -> douze bis, 5 ter -> cinq ter.
### 글자 이름
- a a, b bé, c cé, d dé, e e, f effe, g gé, h ache, i i, j ji, k ka, l elle, m emme, n enne, o o, p pé, q ku, r erre, s esse, t té, u u, v vé, w double vé, x ixe, y i grec, z zède.
- 부호가 있는 글자: é e accent aigu, è e accent grave, ê e accent circonflexe, ë e tréma, ç cé cédille. 두 번 겹치면 deux elle / double elle.
- 분자와 규격: CO2 -> cé o deux, H2O -> ache deux o, B12 -> bé douze, A4 -> a quatre, 5G -> cinq gé, G7 -> gé sept.

## 10. 로마 숫자
- 군주, 교황: Ier -> premier(여성 Ire -> première), II부터 기수: Louis XIV -> Louis quatorze, Élisabeth II -> Élisabeth deux, Benoît XVI -> Benoît seize.
- 세기, 공화국, 구, 올림픽 회차는 서수이고 e가 붙습니다: XIXe -> dix-neuvième, Ve République -> cinquième République, XXXIIIe olympiade -> trente-troisième olympiade. e가 빠진 `XIX siècle`도 siècle 앞이면 서수로 읽습니다.
- 장, 권, 막, 부록, 전쟁 뒤에 오면 기수: chapitre IX -> chapitre neuf, tome II -> tome deux, acte II -> acte deux. 관용: acte Ier, chapitre Ier -> premier. acte I은 acte un / acte premier.
- 앞에 오면 서수: le IIe acte -> le deuxième acte.
- 단독 대문자 I, V, X, C, D, L, M은 앞 낱말(왕 이름, chapitre 등)이 없으면 글자입니다: M. -> monsieur, vitamine C -> vitamine cé, Charles X -> Charles dix, Malcolm X -> Malcolm ixe.

## 11. 약어
- 호칭: M. monsieur, MM. messieurs, Mme madame, Mmes mesdames, Mlle mademoiselle, Dr docteur, Pr professeur, Me maître(변호사, 공증인), Mgr monseigneur, St/Ste saint/sainte, Vve veuve. 뒤에 이름이 있을 때만 바꿉니다.
- 주소: av. avenue, bd / bld / boul. boulevard, r. rue, pl. place, rte route, imp. impasse, chem. chemin, fg faubourg, bât. bâtiment, appt / apt appartement, ét. étage, RDC rez-de-chaussée, BP bé pé / boîte postale.
- 참조: p. page, pp. pages, art. article, chap. chapitre, t. tome, vol. volume, éd. édition, fig. figure, cf. confer(선호) / voir, n° numéro, nos numéros, réf. référence, ibid. ibidem.
- 일반: etc. et cetera, c.-à-d. c'est-à-dire, p. ex. / par ex. par exemple, env. environ, max. maximum, min. minimum, tél. téléphone, hab. habitants, pers. personnes, svp s'il vous plaît, N.B. nota bene, qté quantité, TTC toutes taxes comprises / té té cé, HT hors taxes / ache té, Cie compagnie, Ets établissements, Sté société.
- 채팅: bcp beaucoup, qqn quelqu'un, qqch quelque chose, rdv rendez-vous, tjs toujours, pdt pendant, pb problème, stp s'il te plaît, auj. aujourd'hui.
- 문장 끝의 etc. 점은 문장 부호를 겸하므로 끝맺음을 잃지 않게 합니다.

## 12. 전자 표기, 연음, 축약
- 이메일: @ -> arobase(선호) / at(이메일에서만, 계정 이름 @compte는 arobase), . -> point, - -> tiret, _ -> tiret bas / underscore / souligné(tiret du 8도 들림). info@exemple.fr -> info arobase exemple point effe erre.
- 도메인: .fr -> point effe erre, .com -> point com, .org -> point org / point o erre gé, .net -> point net, .eu -> point e u.
- URL: www. -> trois double vé / double vé double vé double vé / triple double vé, / -> slash(선호) / barre oblique, https:// -> 보통 읽지 않습니다.
- 낱말로 읽을 수 있는 이름은 낱말로, 아니면 글자로 읽습니다. 확장자: .pdf -> point pé dé effe, .jpg -> point ji pé gé.
- 버전: v3.0 -> version trois point zéro / vé trois point zéro, 2.4.1 -> deux point quatre point un.
- 해시태그: #JournéeDuVélo -> hashtag(선호) / mot-dièse / dièse + 대문자에서 나눈 낱말. @compte -> arobase compte.
- 관사와 전치사 축약: huit, onze(와 onzième) 앞에서는 줄지 않습니다: le 8, le 11, de 11 h -> de onze heures, plus de 11 -> plus de onze. un 앞에서 수를 셀 때는 줄어듭니다: plus d'1 million -> plus d'un million. 번호 un 앞은 줄지 않습니다: le 1 -> le un.
- 글자 이름이 모음으로 시작하면 줄어듭니다: l'A7, l'N12는 쓰지 않고 la N12(la nationale). 원문의 관사를 바꾸지 않습니다.
- 연음은 철자에 나타나지 않지만 소리에 영향을 줍니다: deux ans [z], six heures [z], neuf heures와 neuf ans [v], vingt ans [t], cent ans [t], quatre-vingts ans [z], deux cents euros [z]. cent un, quatre-vingt-un, quatre-vingt-onze에서는 연음하지 않습니다.
- six, dix, huit의 끝 자음은 자음 앞에서 빠집니다: six jours, dix pour cent, huit mois. 그래서 숫자를 낱말로 바꾼 뒤 명사와 붙여 음성 엔진에 넘겨야 합니다.

## 13. 읽기를 가르는 단서
- 뒤에 명사, 단위, 통화 -> 수량. 앞에 n°, code, page, article, ligne, vol, train -> 번호(성 일치 없음).
- `en`, `depuis`, `dès`, `avant` + 1000~2100의 4자리 -> 연도. 뒤에 셀 수 있는 명사가 있으면 수량: 2 019 spectateurs, 2019 spectateurs -> deux mille dix-neuf spectateurs(읽기는 같음). 1998 personnes -> mille neuf cent quatre-vingt-dix-huit personnes.
- `appelez le`, `composez le`, `au`, `tél.` + 두 자리 묶음 -> 전화.
- a/b: a와 b가 날짜 범위이고 le, du, au, avant이 앞에 있으면 날짜; note, avis -> sur; des, les 뒤나 재료 앞 -> 분수.
- a-b: 운동 문맥은 점수, 단위나 명사가 뒤에 오면 à, loi/référence 뒤는 tiret.
- `h` 앞의 0~24 -> 시각. toutes les, pendant, sous, en 뒤 -> 길이.
- `M.` + 대문자 이름 -> monsieur, 숫자 + `M` -> million(s).
- `F`: 숫자 뒤이고 옛 가격이면 francs, 좌석이나 문 번호면 글자 effe.

## 14. 단순한 시스템이 자주 틀리는 10가지
1. 71, 91을 `soixante-onze`, `quatre-vingt et onze`로 읽음. 정답은 soixante et onze, quatre-vingt-onze.
2. 1로 끝나는 수의 여성 일치를 빠뜨림: 21 h -> vingt et une heures, 81 voix -> quatre-vingt-une voix.
3. 100, 1000 앞에 un을 넣음: un cent, un mille은 틀림.
4. 1일을 `un mai`로 읽거나, 반대로 2일 이후를 서수로 읽음.
5. 쉼표를 천 단위로, 점을 소수점으로 읽음(영어식): 12,5와 128.450.
6. million, milliard 뒤의 de를 빠뜨림: 3 M€ -> trois millions d'euros.
7. Ier, XIXe를 글자로 읽거나, 왕 이름의 II 이상을 서수로 읽음.
8. 날짜를 mm/dd로 읽음: 05/11 -> cinq novembre.
9. 전화번호를 한 자리씩 또는 큰 수로 읽고 두 자리 묶음을 지키지 않음. 묶음 앞의 0도 빠뜨림.
10. 금액의 소수를 virgule로 읽거나 기호 위치대로 읽음: 14,90 € -> quatorze euros quatre-vingt-dix.
