# Prints the definitions in a glue source whose first line matches the regex `re` (awk -v re=...):
# a function to the `}` that closes it at the line's start, a one-line definition or declaration
# (ending in `;` or `}`) on its own. For host tests that run the glue's real code (bye-simple).
$0 ~ re {
    if ($0 ~ /[;}][ \t]*(\/\*.*\*\/)?[ \t]*$/ && $0 !~ /\{[ \t]*$/) { print; next }
    p = 1
}
p { print }
p && /^}/ { p = 0 }
