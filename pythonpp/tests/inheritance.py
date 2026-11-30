class MyError(Exception):
    pass

try:
    raise MyError("custom")
except MyError as e:
    print(e)

try:
    raise MyError("again")
except Exception as e:
    print("as exception")
    print(e)

try:
    x = 1 / 0
except ArithmeticError as e:
    print("arithmetic")

try:
    raise ValueError("v")
except Exception:
    print("plain catches")

try:
    raise TypeError("t")
except:
    print("bare catches")

print(isinstance(MyError("m"), Exception))
print(isinstance(MyError("m"), MyError))

class A:
    def f(self):
        return "A"

class B(A):
    pass

class C(A):
    def f(self):
        return "C"

b = B()
c = C()
print(b.f())
print(c.f())
print(isinstance(b, A))
print(isinstance(c, A))
print(isinstance(c, B))
