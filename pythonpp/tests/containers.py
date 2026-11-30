xs = [1, 2, 3]
print(xs)
print(xs[0])
print(xs[2])
xs[1] = 20
print(xs)
print(len(xs))
print(2 in xs)

ys = []
ys.append(10)
ys.append(20)
print(ys)
total = 0
for x in ys:
    total = total + x
print(total)

d = {"a": 1, "b": 2}
print(d)
print(d["a"])
d["c"] = 3
print(d)
print(len(d))
print("b" in d)
for k in d:
    print(k)

s = "abc"
for ch in s:
    print(ch)
print(s[0])
print(len(s))
print("b" in s)
