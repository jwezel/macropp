try:
    try:
        x = 1 / 0
    except ZeroDivisionError as e:
        raise ValueError("bad") from e
except ValueError as e:
    print(e)
    print(e.__cause__)

try:
    try:
        raise TypeError("inner")
    except TypeError:
        raise
except TypeError as e:
    print(e)
