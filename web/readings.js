// The engine validates and renders these directives. These predicates only narrow
// the choices presented for a selection, e.g. "09/25" can be a date or a fraction.
const labels = {
  "@digits": "한 자리씩", "@cardinal": "일반 수량", "@native": "고유어 수", "@sino": "한자어 수",
  "@ordinal": "서수", "@year": "연도", "@decimal": "소수", "@alphabet": "철자 읽기",
  "@date": "날짜", "@date-mdy": "월·일·년", "@date-dmy": "일·월·년", "@time": "시각",
  "@currency": "금액", "@percent": "퍼센트", "@measure": "측정값", "@unit": "단위",
  "@counter": "수와 단위 명사", "@fraction": "분수", "@range": "범위", "@score": "점수",
  "@math": "수식", "@phone": "전화번호", "@version": "버전", "@ip": "IP 주소",
  "@address": "주소", "@email": "이메일", "@url": "웹 주소", "@preserve": "원문 유지",
  "@skip": "읽기 생략", "@join": "붙여 읽기", "@pronounce": "한국어 발음", "@nodict": "사전 없이",
  "@break:1": "공백으로 끊기", "@break:2": "쉼표로 끊기", "@break:3": "마침표로 끊기",
  alias: "발음 직접 지정", groups: "자리 묶어 읽기",
};

export function readingLabel(payload) {
  if (Object.hasOwn(labels, payload)) return labels[payload];
  if (!payload.startsWith("@")) return payload;
  if (payload.startsWith("@digits:")) return "자리 묶음 " + payload.slice(8);
  if (payload.startsWith("@mark")) return payload.includes(":") ? "위치 표시 · " + payload.slice(6) : "위치 표시";
  if (/^@(dictionary|exact):/.test(payload)) return "사전 · " + payload.split(":")[1];
  return "읽기 지시";
}

export function choicesFor(text, language) {
  const choices = [];
  const offer = (test, ...keys) => { if (test) choices.push(...keys); };
  const ko = language === "ko-KR";
  const digits = /^\d+$/.test(text);
  const number = /^[+-]?\d+(?:\.\d+)?$/.test(text);
  offer(digits, "@digits", "groups");
  offer(/^[+-]?\d+$/.test(text), "@cardinal");
  offer(ko && /^\d{1,2}$/.test(text), "@native");
  offer(ko && number, "@sino");
  offer(/^\d{4}$/.test(text), "@year");
  offer(digits, "@ordinal");
  offer(number && text.includes("."), "@decimal");
  offer(/^[a-z\d]+$/i.test(text) && /[a-z]/i.test(text), "@alphabet");
  offer(/^\d{2,4}[-/.]\d{1,2}[-/.]\d{1,2}$/.test(text), "@date");
  offer(/^\d{1,2}[-/.]\d{1,2}[-/.]\d{2,4}$/.test(text), "@date-mdy", "@date-dmy");
  offer(/^\d{1,2}:\d{2}(:\d{2})?$/.test(text), "@time");
  offer(/^[\d,.\s+\-₩$€£¥원엔달러유로]+$/u.test(text) && /[₩$€£¥원엔달러유로]/u.test(text) || /^(?:[A-Z]{3}\s*[\d,.]+|[\d,.]+\s*[A-Z]{3})$/.test(text), "@currency");
  offer(/^[+-]?\d+(?:\.\d+)?\s*%$/.test(text), "@percent");
  offer(/^\d+\s*\/\s*\d+$/.test(text), "@fraction");
  offer(/^\d+\s*[~–-]\s*\d+$/.test(text), "@range");
  offer(/^\d+\s*[:-]\s*\d+$/.test(text), "@score");
  offer(/^[\d.\s+*/×÷=()-]+$/.test(text) && /[+*/×÷=-]/.test(text), "@math");
  offer(/^[+-]?\d+(?:\.\d+)?\s*(?:[a-zA-Z°℃㎏㎝]+)$/.test(text), "@measure", "@unit");
  offer(ko && /^\d+\s*[가-힣]+$/.test(text), "@counter");
  offer(/^[+()\d\s-]+$/.test(text) && text.replace(/\D/g, "").length >= 7, "@phone");
  offer(/^v?\d+(?:\.\d+){1,3}$/i.test(text), "@version");
  offer(/^\d{1,3}(?:\.\d{1,3}){3}$/.test(text), "@ip");
  offer(/^\S+@[^@\s]+$/.test(text), "@email");
  offer(/^(?:https?:\/\/|www\.)\S+$/.test(text) || /^[\w.-]+\/[\w./?&=%-]+$/.test(text), "@url");
  offer(ko && /[가-힣].*\d/u.test(text), "@address");
  choices.push("alias");
  offer(ko && /[가-힣]/.test(text), "@pronounce");
  offer(/\s/u.test(text), "@join");
  offer(/[\p{L}\p{N}]/u.test(text), "@break:1", "@break:2", "@break:3");
  choices.push("@preserve", "@skip", "@nodict");
  return choices;
}
