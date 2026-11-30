a = {1, 2, 2, 3}
print(a)
print(len(a))
print(2 in a)
print(4 in a)
for x in a:
    print(x)
b = {1}
print(b)
c = set()
print(c)
d = set([3, 3, 4])
print(d)
x = a.add(9)
print(a)

b = {1, 2, 3}
c = {3, 4}
print(b | c)
print(b & c)
print(b - c)
print(b ^ c)
print(b.union({4}, [5, 5]))
print(b.intersection({2, 3, 4}, [3, 5]))
print(b.difference({1}, [2]))
print(b.symmetric_difference({3, 4}))
print(b.issubset({1, 2, 3, 4}))
print(b.issuperset({1, 2}))
print(b.isdisjoint({4, 5}))
print(b)

d = b.copy()
ignored = d.add(9)
print(d)
ignored = d.update({4}, [5, 5])
print(d)
ignored = d.discard(9)
ignored = d.discard(42)
print(d)
ignored = d.remove(5)
print(d)
popped = d.pop()
print(popped)
print(d)
ignored = d.intersection_update({3, 4, 5})
print(d)
ignored = d.difference_update({4})
print(d)
ignored = d.symmetric_difference_update({3, 7})
print(d)
ignored = d.clear()
print(d)

e = {1, 2, 3}
e |= {4}
e &= {2, 3, 4}
e -= {2}
e ^= {3, 5}
print(e)
