build:
	gcc -o bin/HTMLviewer main.c `pkg-config --cflags --libs gtk+-3.0 webkit2gtk-4.1`
run: build
	./bin/HTMLviewer
clean:
	rm -f bin/*