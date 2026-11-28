//@levels atom > postfix > unary > mul > add > mixfix > cmp > assign

//@add [infixl add] :a "+" :b:mul => add(:a, :b)
//@mul [infixl mul] :a "*" :b:unary => mul(:a, :b)
//@wrogglify [infixl mixfix] :a "*%" :b:add "-&" :c:atom => wrogglify(:a, :b, :c)

int answer = 1 + 41;
int product = 6 * 7;
int nested = 1 + 2 * 3;

name *% ext -& ".dop"
name *% typePref + ext -& ".yaml"
