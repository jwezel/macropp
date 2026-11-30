class A:
    def f(self):
        return "A"

class B:
    def g(self):
        return "B"

class C(A, B):
    pass

c = C()
print(c.f())
print(c.g())
print(isinstance(c, A))
print(isinstance(c, B))

class Base:
    def __init__(self, x):
        self.x = x

    def value(self):
        return self.x

class Derived(Base):
    def __init__(self, x, y):
        super().__init__(x)
        self.y = y

    def value(self):
        return super().value() + self.y

d = Derived(10, 5)
print(d.x)
print(d.y)
print(d.value())
