class Point:
    def __init__(self, x, y):
        self.x = x
        self.y = y

    def norm(self):
        return self.x * self.x + self.y * self.y

p = Point(3, 4)
print(p.norm())
print(p.x)
p.x = 5
print(p.x)

class Counter:
    def __init__(self, start):
        self.value = start

    def add(self, amount):
        self.value = self.value + amount
        return self.value

c = Counter(10)
print(c.add(5))
print(c.add(2))
print(c.value)
