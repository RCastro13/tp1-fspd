TARGET = main

OBJDIR = obj
BINDIR = bin

SRCS = main.c passa_tempo.c

OBJS = $(SRCS:%.c=$(OBJDIR)/%.o)

CC = gcc
CFLAGS = -O2 -Wall -pthread

all: build

build: $(BINDIR)/$(TARGET)

#Linkagem final
$(BINDIR)/$(TARGET): $(OBJS) | $(BINDIR)
	$(CC) $(CFLAGS) -o $@ $(OBJS)

#Compilação dos .o dentro de obj/
$(OBJDIR)/%.o: %.c | $(OBJDIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJDIR):
	mkdir -p $(OBJDIR)

$(BINDIR):
	mkdir -p $(BINDIR)

run: build
	./$(BINDIR)/$(TARGET) 

clean:
	rm -rf $(OBJDIR) $(BINDIR) *~ core
