xs = [1, 2, 3, 4, 5]
print(xs[1:4])
print(xs[:2])
print(xs[2:])
print(xs[:])
print(xs[::2])
print(xs[::-1])
print(xs[-2:])
print(xs[1:-1])

s = "abcdef"
print(s[1:4])
print(s[::-1])
print(s[::2])

xs = [1, 2, 3, 4, 5]
xs[1:4] = [7, 8]
print(xs)
xs[2:2] = [5, 6]
print(xs)
xs[::2] = [10, 20, 30]
print(xs)
xs[::-1] = [1, 2, 3, 4, 5, 6]
print(xs)
xs[-2:] = []
print(xs)
xs[:] = "ab"
print(xs)

ys = [1, 2, 3]
ys[1:] += [4]
print(ys)

zs = [1, 2, 3, 4]
zs[3:1] = [9]
print(zs)
