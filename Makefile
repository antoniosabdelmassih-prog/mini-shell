myshell: command.o tokenizer.o
	g++ command.o tokenizer.o -o myshell
command.o: command.cc command.h tokenizer.h
	g++ -c command.cc -o command.o
tokenizer.o: tokenizer.cc tokenizer.h
	g++ -c tokenizer.cc -o tokenizer.o
clean:
	rm -f *.o myshell
