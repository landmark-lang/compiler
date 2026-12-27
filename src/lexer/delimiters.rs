use crate::model::token::{Token, TokenKind as K};

/// Keep a matching table even for an unfinished function. When a different
/// closer arrives, recover at the closest compatible opener and diagnose the
/// skipped opener rather than marking the rest of the file as mismatched.
pub fn delimiter_pairs(
    tokens: &[Token],
    mut report: impl FnMut(usize, String),
) -> (Vec<Option<usize>>, usize) {
    let mut pairs = vec![None; tokens.len()];
    let mut stack: Vec<(usize, K)> = Vec::new();
    // Track counts so a long sequence of unmatched closers cannot rescan
    // the entire opener stack once per character.
    let mut counts = std::collections::HashMap::<K, usize>::new();
    let mut deepest = 0;
    for (i, t) in tokens.iter().enumerate() {
        let close = match t.kind {
            K::LBrace => K::RBrace,
            K::LBracket => K::RBracket,
            K::LParen => K::RParen,
            K::RBrace | K::RBracket | K::RParen => {
                if counts.get(&t.kind).copied().unwrap_or(0) != 0 {
                    while stack.last().is_some_and(|(_, k)| *k != t.kind) {
                        let (j, k) = stack.pop().unwrap();
                        *counts.get_mut(&k).unwrap() -= 1;
                        report(
                            j,
                            format!("Unclosed '{}' before '{}'", tokens[j].value, t.value),
                        );
                    }
                    let (j, _) = stack.pop().unwrap();
                    *counts.get_mut(&t.kind).unwrap() -= 1;
                    pairs[i] = Some(j);
                    pairs[j] = Some(i);
                } else {
                    report(i, format!("Unexpected '{}'", t.value));
                }
                continue;
            }
            _ => continue,
        };
        stack.push((i, close));
        *counts.entry(close).or_default() += 1;
        deepest = deepest.max(stack.len());
    }
    for (i, _) in stack.into_iter().rev().take(8) {
        report(i, format!("Unclosed '{}'", tokens[i].value));
    }
    (pairs, deepest)
}
