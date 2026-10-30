#!/bin/sh
# Создаёт locales/<язык>.catkeys из locales/en.catkeys и translations/<язык>.tsv.
#
# Порядок работы:
#   1) make catkeys        - makefile-engine соберёт locales/en.catkeys из
#                            исходников (в нём ПРАВИЛЬНАЯ контрольная сумма);
#   2) tools/mkcatkeys.sh  - подставит переводы в копии en.catkeys;
#   3) make && make bindcatalogs - соберёт программу и вшьёт каталоги.
#
# translations/<язык>.tsv: "английская строка<TAB>перевод" по одной в строке.
# Строки, которых нет в словаре, остаются английскими (в stderr - список).
cd "$(dirname "$0")/.." || exit 1

SRC=locales/en.catkeys
if [ ! -f "$SRC" ]; then
    echo "Нет $SRC - сначала выполните: make catkeys" >&2
    exit 1
fi

for tsv in translations/*.tsv; do
    code=$(basename "$tsv" .tsv)
    case "$code" in
        ru) name=russian ;;
        de) name=german ;;
        fr) name=french ;;
        es) name=spanish ;;
        it) name=italian ;;
        be) name=belarusian ;;
        eo) name=esperanto ;;
        *)  name=$code ;;
    esac
    awk -F'\t' -v OFS='\t' -v lang="$name" -v code="$code" '
        NR == FNR { dict[$1] = $2; next }           # первый файл - словарь
        FNR == 1  { $2 = lang; print; next }        # заголовок: язык
        {
            if ($1 in dict) $4 = dict[$1]; else {
                miss++; print "[" code "] нет перевода: " $1 > "/dev/stderr"
            }
            print
        }
        END { if (miss) print "[" code "] без перевода: " miss > "/dev/stderr" }
    ' "$tsv" "$SRC" > "locales/$code.catkeys"
    echo "locales/$code.catkeys готов"
done
