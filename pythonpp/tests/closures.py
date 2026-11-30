def outer(x):
    def inner(y):
        return x + y
    return inner

f = outer(10)
print(f(5))

def outer2():
    x = 1
    def inc():
        nonlocal x
        x = x + 1
        return x
    return inc

g = outer2()
print(g())
print(g())

x = 1

def setx():
    global x
    x = 5

y = setx()
print(x)

def make():
    fs = []
    for i in range(3):
        def f():
            return i
        fs.append(f)
    return fs

fs = make()
print(fs[0]())
print(fs[1]())
print(fs[2]())
