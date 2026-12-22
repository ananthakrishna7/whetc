import sys


def third_word(line):
    return line.split()[2]


for line in sys.stdin:
    print(third_word(line))
