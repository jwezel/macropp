def check(x):
    if x < 0:
        raise ValueError("negative")
    return x

try:
    print(check(1))
    print(check(-1))
except ValueError as e:
    print(e)
finally:
    print("cleanup")

try:
    x = 1 / 0
except ZeroDivisionError:
    print("zero")
else:
    print("no error")

try:
    print("body")
finally:
    print("fin")

def f():
    try:
        return 1
    finally:
        print("finally in f")

print(f())
