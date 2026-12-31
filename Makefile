CC=gcc
TESTDIR=tests
DISTDIR=dist
SRCDIR=src
# the library is C99; C++ compilers (the g++ CI job builds the C files as C++)
# keep their default standard
CSTD=-std=c99
CWARN=-Wstrict-prototypes
ifneq (,$(findstring ++,$(CC)))
CSTD=
CWARN=
endif
COMPFLAGS=$(CSTD) -Wall -Wpedantic -Winline -Wextra -Wno-long-long -Wshadow $(CWARN)
# the library itself is also clean of implicit conversions
LIBWARN=-Wconversion


all: count_min_sketch
	$(CC) $(DISTDIR)/count_min_sketch.o $(TESTDIR)/count_min_sketch_test.c $(CCFLAGS) $(COMPFLAGS) -lm -o ./$(DISTDIR)/cms

debug: COMPFLAGS += -g
debug: all

release: COMPFLAGS += -O3
release: all

# build the tests with AddressSanitizer + UndefinedBehaviorSanitizer; any
# sanitizer report makes the test binary exit non-zero (use `make runtests`)
sanitize: COMPFLAGS += -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=undefined
sanitize: test

test: COMPFLAGS += -coverage
test: count_min_sketch
	$(CC) $(DISTDIR)/count_min_sketch.o $(TESTDIR)/test_cms.c $(CCFLAGS) $(COMPFLAGS) -lm -lcrypto -o ./$(DISTDIR)/test -g

# The public header must compile on its own (include what it uses)
check-headers:
	$(CC) $(COMPFLAGS) $(CCFLAGS) -Wno-unused-function -fsyntax-only -x c $(SRCDIR)/count_min_sketch.h
	@ echo "header compiles on its own"

runtests:
	@ if [ -f "./$(DISTDIR)/test" ]; then ./$(DISTDIR)/test; fi

clean:
	if [ -f "./$(DISTDIR)/count_min_sketch.o" ]; then rm -r ./$(DISTDIR)/count_min_sketch.o; fi
	if [ -f "./$(DISTDIR)/cms" ]; then rm -r ./$(DISTDIR)/cms; fi
	if [ -f "./$(DISTDIR)/test" ]; then rm -rf ./$(DISTDIR)/*.gcno; fi
	if [ -f "./$(DISTDIR)/test" ]; then rm -rf ./$(DISTDIR)/*.gcda; fi
	if [ -f "./$(DISTDIR)/test" ]; then rm -r ./$(DISTDIR)/test; fi
	rm -f ./*.gcno
	rm -f ./*.gcda
	rm -f ./*.gcov

count_min_sketch:
	$(CC) -c $(SRCDIR)/count_min_sketch.c -o $(DISTDIR)/count_min_sketch.o $(CCFLAGS) $(COMPFLAGS) $(LIBWARN) -g
