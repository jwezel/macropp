xs = [1, 2, 3, 4, 5]
print([x * 2 for x in xs])
print([x * 2 for x in xs if x > 3])
print({x * x for x in xs})
print({x: x * x for x in xs})
print({x: x * x for x in xs if x % 2 == 0})

x = 100
print([x for x in [1, 2, 3]])
print(x)
print(len([i for i in range(5)]))
