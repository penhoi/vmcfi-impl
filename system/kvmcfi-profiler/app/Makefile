all: profiler 


profiler: profiler.cpp ../com/rcdbuf.c
	gcc -c ../com/rcdbuf.c -o rcdbuf.o 
	g++ -c profiler.cpp -o profiler.o
	g++ rcdbuf.o  profiler.o -o profiler -lpthread


clean:
	rm -rf profiler *.o
