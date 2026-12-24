# Q01: Letters that the font doesn't have show a crossed box

Screen: Reader page  
Level: Major  
State: fixed

## Steps

1. Open a book with U+2060 (word joiner), U+2011 (non-breaking hyphen) or U+1E34 in its text.
2. Turn to that page.

## What happens

A light crossed box stands where the letter should be. The word joiner is the common one: it has no shape at all, and many e-books put it before every dash. The two novels that were checked show 458 and 523 of these boxes. In 9 of 240 articles there is a letter that the font lacks, 32 different ones: Chinese and Japanese signs, four pictures (emoji), a sixth as a fraction, the sign for degrees Celsius, a raised minus, U+0251 and U+1E35. Press replaces some of them since.

## What the spec says

No missing letters: a page shows the text of the file. The word joiner should draw nothing, like U+FEFF does already. U+2011 should look like a hyphen. A letter with a mark that the font lacks could fall back to the letter without it, or to another font.

## Evidence

`Q01.png`

Test: `test_t06_text.Books.test_a_word_joiner_is_not_drawn` in `test/lampsim`.

## Where to look

`lib/Epub/Epub/parsers/VisibleTextUtils.h` skips U+FEFF, not U+2060. The hyphenation patterns and the word breaks must still see the place, because a line can't break at a word joiner.

## Fix

Characters without a shape draw nothing in every font and still steer the lines (the word joiner since the screens were merged; now the unseen signs of mathematics, all variation selectors and tags too). A sign that a font lacks is written with characters it has, from a short table in `lib/EpdFont/LampStandIn.cpp`: a hyphen for U+2011, °C for U+2103, small figures and a fraction slash for a sixth. A letter with a mark falls back to the letter, with the mark when the font has it: U+1E34 and U+1E35 are K and k with the line below. U+0251 is drawn as the Greek alpha. Measuring and drawing read the same changed text, so lines keep their width.

What stays a box: Chinese and Japanese signs, emoji, and symbols such as stars and box drawings. No font on the reader has them. The box is the font's sign for a letter it lacks, and it tells the truth. `prove.py` now lists the letters that were drawn as a box (`boxes`); its rule "letters" still asks the font file, so it also names letters that the reader writes with others.
