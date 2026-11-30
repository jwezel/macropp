def inner(n):
    i = 0
    while i < n:
        yield i
        i += 1

def outer(n):
    yield "start"
    yield from inner(n)
    yield "end"

print(list(outer(3)))

def mixed():
    yield from [1, 2]
    yield from (3, 4)
    yield from {5, 6}
    yield from "ab"
    yield from range(2)

print(list(mixed()))

def counter(n):
    yield from range(n)

total = 0
for x in counter(4):
    total += x
print(total)
