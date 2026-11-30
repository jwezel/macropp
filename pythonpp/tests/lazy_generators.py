def gen(n):
    i = 0
    while i < n:
        yield i
        i += 1

for x in gen(3):
    print(x)

g = gen(2)
print(next(g))
print(next(g))
print(next(g, "done"))
print(gen(3))

def evens(n):
    for i in range(n):
        if i % 2 == 0:
            yield i

print(list(evens(6)))
print(sum(evens(6)))

def fib(n):
    a = 0
    b = 1
    i = 0
    while i < n:
        yield a
        c = a + b
        a = b
        b = c
        i += 1

print(list(fib(8)))
