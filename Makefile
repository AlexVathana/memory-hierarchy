CXX = g++

SRC = main.cpp
OUT = memhier

build:
	${CXX} ${SRC} -o ${OUT}

run:
	./${OUT} < trace.dat