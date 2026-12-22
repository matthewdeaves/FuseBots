#!/usr/bin/env python3
"""Scores judge answers: score.py design.md|engineering.md ANSWERS.txt...   (one answers file per area)

Category = 1 + 9 x passed / applicable, rounded half up; a serious fail caps it at 5. Overall = mean of the categories.
Exits 1 when a check is unanswered or unknown.
"""
import re
import sys
from pathlib import Path

CHECK = re.compile(r'^- ([EP]\d+\.\d+)( !)?', re.M)
ANSWER = re.compile(r'^\s*-?\s*([EP]\d+\.\d+)\s+(pass|fail|n/a)\b\s*(.*)$', re.I)


def half_up(value):
    return int(value + 0.5)


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    rubric = Path(sys.argv[1])
    if not rubric.exists():
        rubric = Path(__file__).with_name(sys.argv[1])
    checks = {name: bool(mark) for name, mark in CHECK.findall(rubric.read_text())}
    bad = False
    for path in map(Path, sys.argv[2:]):
        answers = {}
        for line in path.read_text().splitlines():
            match = ANSWER.match(line)
            if match:
                answers[match[1].upper()] = (match[2].lower(), match[3])
        wrong = sorted(set(checks) ^ set(answers))
        categories = {}
        for name, serious in checks.items():
            result = answers.get(name, ('n/a', ''))[0]
            if result != 'n/a':
                categories.setdefault(name.split('.')[0], []).append((result == 'pass', serious))
        scores = {}
        for name, results in categories.items():
            score = half_up(1 + 9 * sum(ok for ok, _ in results) / len(results))
            scores[name] = min(score, 5) if any(s and not ok for ok, s in results) else score
        overall = half_up(sum(scores.values()) / len(scores)) if scores else 'none'
        print('%-18s overall %-4s %s' % (path.stem, overall, ' '.join('%s=%s' % item for item in scores.items())))
        for name, (result, evidence) in answers.items():
            if result == 'fail':
                print('   %s%s %s' % (name, ' !' if checks.get(name) else '', evidence))
        if wrong:
            bad = True
            print('   unanswered or unknown: ' + ' '.join(wrong))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
