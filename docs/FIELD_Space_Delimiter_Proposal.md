# FIELD$ with a space as the delimiter: a fix proposal

*20 December 2026. A proposal: nothing in the firmware has been changed.*

Written against PicoMite main at 9e1e5b7 (line numbers are that commit's), and checked on the Pico Computer 3 running V8.00.00RC6, whose `fun_field()` is the same. The code, the cases and the patch are in `docs/field_space_test/`.

It began with a user's comment on the rule sheet that teaches local AI models MMBasic: "FIELD$ doesn't accept " " as the delimiter ... unless you've resolved that limitation". It hasn't been resolved. The code is the same in every copy of the firmware here, from 5.08 to RC7, and in the CMM2's.

## 1. Summary

**What is wrong.** There are three faults and one mistake in the manual:

1. **A space as the delimiter gives wrong fields.** The manual says a space "cannot be used as a delimiter", but FIELD$ accepts one. It then works only when the words are exactly one space apart, with none at the start. Otherwise a field comes back twice and the rest are out by one: `Field$("MOVE   3  4", n, " ")` gives MOVE, 3, 3, 3 for n = 1 to 4.
2. **An opening quote as the last character returns a byte from beyond the string.** On the PC3, `s = "a,'"` after `s` had held `"a,'xyz"` makes `Field$(s, 2, ",", "'")` two characters long: `'x`, where the `x` is left over from the old value.
3. **The leading-space trim reads past the end of the string.** This has no effect on any answer, but it is a read of memory the string doesn't own.
4. **The manual's quoted example is wrong.** It says `FIELD$("foo, 'boo, zoo', doo", 2, ",", "'")` is `boo, zoo`. The firmware returns `'boo, zoo'`, with the quotes, and always has.

**The proposal.**
- When a space is one of the delimiters, FIELD$ splits words (fix B, section 3): a run of spaces counts as one delimiter, spaces at the start or end are not fields, and spaces next to another delimiter belong to it.
- Fix the quote fault with one line in `scan_for_delimiter()`.
- Bound the trim to the string's length.
- Correct the manual: it should say what a space now does, and that quotes are kept.

The patch adds 23 lines to `core/Functions.c` and changes 4 (section 5).

**What changes for existing programs.** Calls whose delimiter string has no space give exactly the answers they give today, except the quote-at-the-end case, which gets the right answer. Calls with a space are the ones the manual says not to make. Among those, text with single spaces gives the same answers as today.

**The decisions** are in section 11. The main one is fix B, the word split, or fix A, where every space counts.

## 2. What FIELD$ does today

`fun_field()` (core/Functions.c:281) does three things in order:
- It counts `nbr - 1` delimiters with `scan_for_delimiter()` (line 225).
- It skips the spaces at the start of the field it lands on.
- It takes the text up to the next delimiter, then drops spaces from the end.

```c
	i = 1;
	while (--fnbr > 0)
	{
		i = scan_for_delimiter(i, p, delims, quotes);
		if (i > *p)
			return;
		i++; // step over the delimiter
	}
	while (p[i] == ' ')
		i++;									  // trim leading spaces
	j = scan_for_delimiter(i, p, delims, quotes); // find the end of the field
```

The trim is why a comma-separated field like `"a , b , c"` comes back as `b` and not ` b `, and it is why a space can't be a delimiter. With `" "`, the counting loop stops on every space. But the trim runs after the counting, and it walks over spaces whether or not they are delimiters. Take `"a  b c"`:

- **Field 2** should be the empty field between the two spaces. The count stops at the second space, and the trim steps over it to `b`.
- **Field 3** starts at `b`, so `b` comes back twice.
- **Field 4** is `c`, one later than it should be.

A space at the start does the same to field 1.

The same happens with a space and another delimiter together. `", "` looks like "a comma or a space", but `"a, b c"` gives a, b, b, c.

**Results from the PC3** (every one also from `field_now()`, the firmware code run on a PC, section 6):

| String | Delimiters | Fields 1, 2, 3, 4 today | The words |
|---|---|---|---|
| `"one two three"` | `" "` | one, two, three, "" | one, two, three |
| `"a  b c"` | `" "` | a, b, b, c | a, b, c |
| `" a b"` | `" "` | a, a, b | a, b |
| `"MOVE   3  4"` | `" "` | MOVE, 3, 3, 3 | MOVE, 3, 4 |
| `"a, b c"` | `", "` | a, b, b, c | a, b, c |
| `"a ,, b"` | `", "` | a, "", "" | a, "", b |

## 3. Two ways to fix it

**Fix A, every space is a delimiter.** A space works as a comma does: two spaces make an empty field. The only change is to skip the leading trim when a space is a delimiter.

**Fix B, FIELD$ splits words.** When a space is one of the delimiters:
- A run of spaces counts as one delimiter.
- Spaces at the start and end of the string are not fields.
- Spaces next to another delimiter are part of that delimiter, so `", "` means "a comma or a space, with any spaces round it".
- Two other delimiters with only spaces between them still mark an empty field, as two commas do today.

For a space alone, this is how awk splits a line by default. When there's no space among the delimiters, nothing changes.

| String | Delimiters | Today | Fix A | Fix B |
|---|---|---|---|---|
| `"a  b c"` | `" "` | a, b, b, c | a, **""**, b, c | a, b, **c**, **""** |
| `" a b"` | `" "` | a, a, b | **""**, a, b | a, **b**, **""** |
| `"MOVE   3  4"` | `" "` | MOVE, 3, 3, 3 | MOVE, **""**, **""**, 3 | MOVE, 3, **4**, **""** |
| `"a b "` | `" "` | a, b, "" | a, b, "" | a, b, "" |
| `"a, b c"` | `", "` | a, b, b, c | a, **""**, b, c | a, b, **c**, **""** |
| `"a , b"` | `", "` | a, "", b | a, "", **""** | a, **b**, **""** |
| `"a ,, b"` | `", "` | a, "", "" | a, "", "" | a, "", **b** |
| `"say 'hello  world' now"`, quotes `"'"` | `" "` | say, 'hello  world', now | the same | the same |

Bold marks a change from today. The full table, with the comma cases that don't change, is in `field_space_test/results.txt`.

**Fix B is recommended.**
- The only reason to give FIELD$ a space is to split words: a command typed at the keyboard, a list of numbers typed with spaces between them, a line of a data file with its columns lined up. Fix A hands the program an empty field for every extra space, and the program then has to skip them, which is the job it wanted FIELD$ to do.
- FIELD$ already treats spaces as padding round a field. Fix B keeps that meaning, and fix A makes a space mean two different things depending on the delimiter string.
- Under fix B, `", "` becomes useful: "comma or space, however spaced". Under fix A it gives empty fields after every comma that is followed by a space, which is most of them.

## 4. The quote fault

`scan_for_delimiter()` skips quoted text like this:

```c
		if (MInStr((char *)quotes, (char)p[i]))
		{ // if we have a quote
			qidx = p[i];
			i++; // step over the opening quote
			while (i < *(unsigned char *)p && p[i] != qidx)
				i++; // skip the quoted text
		}
```

When the opening quote is the string's last character, `i++` takes `i` to one past the end, and the loop's own `i++` then takes it to two past. FIELD$ copies up to there, so the field gets the byte after the string. That byte is whatever is in the buffer: a 0 for a fresh string, or a character left from a longer value the variable held before. The PC3 returned `'x` in the example in section 1.

Elsewhere the scan stops at one past the end at most, which is what FIELD$ expects. So the fix is to say so when it returns:

```c
	return i > *p ? *p + 1 : i; // an opening quote as the last character must not take the end past the string
```

`scan_for_delimiter()` is used by nothing but FIELD$ (and `MInStr()` by nothing but the two of them), so no other command can notice.

## 5. The patch

The patch for fix B, with the quote fix and the bounded trim, is `field_space_test/fix_b.patch`. It applies cleanly to main at 9e1e5b7 with `git apply`.

```diff
--- a/core/Functions.c
+++ b/core/Functions.c
@@ -236,7 +236,7 @@
 				i++; // skip the quoted text
 		}
 	}
-	return i;
+	return i > *p ? *p + 1 : i; // an opening quote as the last character must not take the end past the string
 }
 /*  @endcond */
 
@@ -277,11 +277,13 @@
 // syntax:  str$ = FIELD$(string1, nbr, string2, string3)
 //          find field nbr in string1 using the delimiters in string2 to separate the fields
 //          if string3 is present any chars quoted by chars in string3 will not be searched for delimiters
+//          if a space is one of the delimiters, a run of spaces is one delimiter, spaces at the start or end
+//          are not fields, and spaces next to another delimiter are part of it
 // Note: this operates on MMBasic strings
 void fun_field(void)
 {
 	unsigned char *p, *delims = (unsigned char *)"\1,", *quotes = (unsigned char *)"\0";
-	int fnbr, i, j, k;
+	int fnbr, i, j, k, len, words;
 	getcsargs(&ep, 7);
 	if (!(argc == 3 || argc == 5 || argc == 7))
 		SyntaxError();
@@ -294,15 +296,32 @@
 		quotes = getstring(argv[6]); // delimiters for quoted text
 	sret = GetTempStrMemory();		 // this will last for the life of the command
 	targ = T_STR;
+	len = *p;
+	words = MInStr((char *)delims, ' '); // a space is a delimiter: FIELD$ splits words
 	i = 1;
+	if (words)
+		while (i <= len && p[i] == ' ')
+			i++; // spaces at the start are not a field
 	while (--fnbr > 0)
 	{
 		i = scan_for_delimiter(i, p, delims, quotes);
-		if (i > *p)
+		if (i > len)
 			return;
 		i++; // step over the delimiter
+		if (words)
+		{
+			if (p[i - 1] == ' ')
+			{
+				while (i <= len && p[i] == ' ')
+					i++; // the rest of a run of spaces
+				if (i <= len && MInStr((char *)delims, (char)p[i]))
+					i++; // one other delimiter after them
+			}
+			while (i <= len && p[i] == ' ')
+				i++; // and the spaces after that
+		}
 	}
-	while (p[i] == ' ')
+	while (i <= len && p[i] == ' ')
 		i++;									  // trim leading spaces
 	j = scan_for_delimiter(i, p, delims, quotes); // find the end of the field
 	*sret = k = j - i;
```

Fix A would be the first hunk, the bounded trim, and `if (!words)` in front of the leading trim, in place of everything in the `if (words)` blocks.

**Cost.**
- About 60 bytes of flash. That's an estimate: the patch hasn't been built.
- No RAM.
- A FIELD$ call with no space among its delimiters does one more `MInStr()` over the delimiter string, a character or two, and otherwise runs the same code as today.

## 6. How it was tested

`field_space_test/run.py` builds `field_test.c` with gcc in WSL and checks the following.

- **The PC harness is the firmware.** `field_now()`, `scan_for_delimiter()` and `MInStr()` in `field_test.c` are the firmware's code, and `run.py` checks them against core/Functions.c word for word. It also checks that `fix_b.patch`, applied to a copy, is the same code as `field_words()`, the harness's fix B.
- **The PC3 agrees.** `python run.py --board` runs the 52 cases on the PC3 (COM7), and all 52 give what `field_now()` gives. The cases are the manual's examples, the conformance suite's, and the space cases above. The same run shows the quote fault on the board.
- **Nothing else changes.** 20,000 random cases were tried, made of `a`, `b`, spaces, commas, semicolons and quotes, with and without a quote character, for fields 1 to 7.
  - Of the cases with no space among the delimiters, all three versions agree on about 8,500. The rest, about 50, have an opening quote as the last character. There today's answer has the extra byte, and both fixes drop it. The count moves a little from run to run, because the PC's byte after the string is sometimes a space, which the end trim then removes.
  - Every one of the 8,099 quote-free cases with a space among the delimiters follows the rule of its fix: for fix B, an awk-style split written separately in Python; for fix A, a split at every delimiter.
- **No reads past the end.** Each string is put in a block of exactly its own size and run under AddressSanitizer. Today's code reads past the end in two places, the leading trim and the quote fault's copy. Both fixes are clean on all 20,052 cases.

**Not yet done:** a firmware build with the patch, run on a board. When it's built, check these on the PC3:
- `run.py --board`. The cases that change are expected to differ from `field_now()` and match fix B. To check that, compare the board with the "Fix B" column of `results.txt`, rather than with "Today".
- The conformance suite's `strings` module, with the new checks in section 9.

## 7. What changes for existing programs

| Call | Change |
|---|---|
| No space among the delimiters, no quote character | None. The same code runs, apart from the bounded trim, which changes no answer. |
| No space among the delimiters, an opening quote as the last character | The field loses the byte from beyond the string. This is the fix. |
| A space alone as the delimiter, words one space apart, none at the start | None (checked on 20,000 random cases, with and without quotes). |
| A space among the delimiters, anything else | Fix B's answers, in place of today's wrong ones. |

The manual has always said a space can't be a delimiter. So the last row is the only one that changes results, and only for programs that went against the manual. A program that worked round today's behaviour by tidying its spaces first gets the same answers.

## 8. The manual and the help

The FIELD$ entry is the same in `PicoMite_User_Manual.docx` and `help.txt` (line 3415). Both say twice that a space can't be used. Proposed text:

> **FIELD$( string1, nbr, string2 [, string3] )**
>
> Returns a particular field in a string with the fields separated by delimiters. 'nbr' is the field to return (the first is nbr 1). 'string1' is the string to search and 'string2' is a string holding the delimiters (more than one can be used). Spaces at the start and end of a field are removed, and if 'nbr' is past the last field an empty string is returned.
>
> If a space is one of the delimiters, the fields are words: a run of spaces counts as one delimiter, spaces at the start or end of 'string1' are ignored, and spaces next to another delimiter are part of it. So FIELD$("MOVE   3  4", 3, " ") is "4", and FIELD$("a, b c", 3, ", ") is "c".
>
> 'string3' is optional and if specified will include characters that are used to quote text in 'string1' (ie, quoted text will not be searched for a delimiter). The quote characters are part of the field returned.
>
> For example:
> s$ = "foo, boo, zoo, doo"
> r$ = FIELD$(s$, 2, ",")
> will result in r$ = "boo". While:
> s$ = "foo, 'boo, zoo', doo"
> r$ = FIELD$(s$, 2, ",", "'")
> will result in r$ = "'boo, zoo'".

The text also corrects the first example's `S$`, which should be `s$`. The release notes need one line, for example: "FIELD$ accepts a space as a delimiter and then splits words; an opening quote at the end of the string no longer adds a stray character."

## 9. The conformance suite

New checks for `mmbasic-conformance/core/strings.bas`, after its other FIELD$ checks. `s$` is already declared there.

```basic
ct_eq_s "field quotes kept", Field$("foo, 'boo, zoo', doo", 2, ",", "'"), "'boo, zoo'"
s$ = "a,'xyz"
s$ = "a,'"
ct_eq_s "field quote at the end", Field$(s$, 2, ",", "'"), "'"
ct_eq_s "field space", Field$("one two three", 2, " "), "two"
ct_eq_s "field spaces run", Field$("MOVE   3  4", 3, " "), "4"
ct_eq_s "field spaces past the end", Field$("MOVE   3  4", 4, " "), ""
ct_eq_s "field space at the start", Field$(" a b", 1, " "), "a"
ct_eq_s "field comma or space", Field$("a, b c", 3, ", "), "c"
ct_eq_s "field comma space comma", Field$("a ,, b", 3, ", "), "b"
ct_eq_s "field space quoted", Field$("say 'hello  world' now", 2, " ", "'"), "'hello  world'"
```

The first check passes on today's firmware. The others need the fix, so they need an `xfail.toml` entry on each station until its firmware has it.

## 10. Other copies of the same code

- **The CMM2** has the same `fun_field()` and `scan_for_delimiter()`, quote fault included, in `CMM2V1.5/Src/Functions.c` (lines 382 and 155 at a8973e7 on `v8-dev`). The same patch applies, by hand, since the CMM2 copy is formatted differently and uses `getargs()`. It goes on `CMM2_todo.md`.
- **The FUZIX `mmb2c` runtime** has `mm_scan_delim()` and `mm_field()` in `Applications/mmb2c/mmb_misc.h` (lines 263 and 278). Its comment says it "mirrors scan_for_delimiter()", so it needs the same change to keep compiled programs in step with the interpreter. Its trim is already bounded, but its scan has the same quote loop. It is in `~/src/FUZIX` in WSL, branch `pc3`, and a copy is in `CMM2V1.5/apps/cc/fuzix/`. The PicoMite's `mmb2csub` has no FIELD$ runtime, so it needs nothing.
- **The MMBasic rule sheet for local AI models** (`VSCode-STM32/blog/p520-local-ai/mmbasic-ai/rules.md`) now says that `" "` works only when words are one space apart. It should be changed when a firmware with the fix is released, and its claims (`claims.py`) with it.

## 11. Decisions

1. **Fix B or fix A.** Recommended: B, for the reasons in section 3.
2. **Quotes in the result.** Recommended: keep them and correct the manual (section 8). A program that reads quoted fields today has to strip the quotes itself, and would lose a real character if FIELD$ started doing it too.
3. **Tabs.** A tab is not trimmed as a space is, today or under either fix. Recommended: leave it so. A tab as the only delimiter works today, and treating it like a space is a separate change.
4. **The CMM2 and the FUZIX runtime.** Recommended: change them with the PicoMite, so that FIELD$ means the same thing everywhere.
