#!/bin/bash

function benc2 {
LNG=$1
L=$2
CP=$3

cd ${LNG} || return 1
wine "../../../tools/hh_compiler/hh_compiler.exe" ${CP} plugins${L}.hhp

( \
	cp -f FarEncyclopedia.${LNG}.chm ../../../../outfinalnew32/Encyclopedia/ && \
	cp -f FarEncyclopedia.${LNG}.chm ../../../../outfinalnew64/Encyclopedia/ && \
	cp -f FarEncyclopedia.${LNG}.chm ../../../../outfinalnewARM64/Encyclopedia/ \
) || return 1

cd ..

}

function blua {

mkdir $1
cd $1 || return 1

python ../../../tools/convert.py "../../../enc_lua/${1}.tsu" utf-8-sig "${1}.tsu" utf-8 -postprocess || return 1
python ../../../tools/lua/scripts/tp2hh.py "${1}.tsu" "${3}" "../../../tools/lua/templates/api.tem" ${2} . || return 1
wine "../../../tools/hh_compiler/hh_compiler.exe" ${2} ${1}.hhp

( \
	cp -f ${1}.chm ../../../../outfinalnew32/Encyclopedia/ && \
	cp -f ${1}.chm ../../../../outfinalnew64/Encyclopedia/ && \
	cp -f ${1}.chm ../../../../outfinalnewARM64/Encyclopedia/ \
) || return 1

cd ..

}

rm -fR enc

cp -R far.git/enc ./ || exit 1

mkdir -p outfinalnew32/Encyclopedia
mkdir -p outfinalnew64/Encyclopedia
mkdir -p outfinalnewARM64/Encyclopedia

pushd enc/tools || exit 1
python tool.make_chm.py
cd ../build/chm

( \
	#benc2 en e 1252 && \
	benc2 ru r 1251 \
) || exit 1

popd

mkdir -p enc/build/lua
pushd enc/build/lua || exit 1

( \
	blua macroapi_manual.ru 1251 "0x419 Russian" && \
	blua macroapi_manual.en 1252 "0x809 English (British)" && \
	blua macroapi_manual.pl 1250 "0x415 Polish" && \
	blua luafar_manual.en   1252 "0x809 English (British)" && \
	blua luafar_manual.pl   1250 "0x415 Polish" \
) || exit 1

popd

#update api.farmanager.com
pushd enc/tools || exit 1
python ./tool.make_inet.py || exit 1
popd
rm -Rf /var/www/api/* || exit 1
cp -Rf enc/build/inet/* /var/www/api/ || exit 1
