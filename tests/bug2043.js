import {assert, assertArrayEquals} from "./assert.js"

function check(re, str, expected) {
    const m = re.exec(str)
    if (expected === null) {
        assert(m, null)
    } else {
        assertArrayEquals([...m], expected)
    }
}

// gives back one character at a time, down to the minimum
check(/^(a*)(a*)$/, "aaa", ["aaa", "aaa", ""])
check(/^(a*)ab/, "aaab", ["aaab", "aa"])
check(/^(a+)ab/, "aab", ["aab", "a"])
check(/^(a+)ab/, "ab", null)
check(/^(a{3,})(a*)b/, "aaaab", ["aaaab", "aaaa", ""])
check(/^(a{3,})ab/, "aaaab", ["aaaab", "aaa"])
check(/^(a{3,})ab/, "aaab", null)
check(/^(a{2,})$/, "a", null)
check(/^(.*)(\d+)$/, "ab123", ["ab123", "ab12", "3"])
check(/^(.*),(.*),(.*)$/, "a,b,c,d", ["a,b,c,d", "a,b", "c", "d"])

// nested loops, each iteration starts afresh
check(/^(?:(a+)(b*))+c/, "aabaabbc", ["aabaabbc", "aa", "bb"])
check(/^(?:a+)+b/, "aaaac", null)
check(/^(?:(a*)b)*$/, "aabab", ["aabab", "a"])
check(/^(?:a*){2,3}b/, "aab", ["aab"])
check(/^(?:(a{2,})b){2}$/, "aabaaab", ["aabaaab", "aaa"])

// case insensitive
check(/^(A+)ab/i, "aAab", ["aAab", "aA"])
check(/^([a-c]*)C$/i, "AbCc", ["AbCc", "AbC"])

// lookaround
check(/^(?=(a*))a*b\1/, "aabaa", ["aabaa", "aa"])
check(/^(?!a*b)a*/, "aac", ["aa"])
check(/(?<=(\d+)(\d+))$/, "1053", ["", "1", "053"])

// must not split surrogate pairs in unicode mode
check(/^(.*)(.)$/u, "\u{1F600}\u{1F601}", ["\u{1F600}\u{1F601}", "\u{1F600}", "\u{1F601}"])
check(/^(.*)(.)$/, "\u{1F600}", ["\u{1F600}", "\uD83D", "\uDE00"])
check(/^(.+)\uDE00/u, "a\u{1F600}", null)
check(/^([\u{1F600}-\u{1F64F}]*)(.)$/u, "\u{1F600}\u{1F601}", ["\u{1F600}\u{1F601}", "\u{1F600}", "\u{1F601}"])
check(/^(.*)(.)$/u, "\uD83D\uD83D\uDE00", ["\uD83D\uD83D\uDE00", "\uD83D", "\u{1F600}"])
