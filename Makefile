# Nome do executável
TARGET = duplas

# Diretórios
OBJDIR = obj
BINDIR = bin

# Arquivos fonte
SRCS = duplas.c passa_tempo.c

# Arquivos objeto (na pasta obj)
OBJS = $(SRCS:%.c=$(OBJDIR)/%.o)

# Compilador e flags
CC = gcc
CFLAGS = -O2 -Wall -pthread

# Regra default (build)
all: build

# Compila e gera o executável
build: $(BINDIR)/$(TARGET)

# Linkagem final
$(BINDIR)/$(TARGET): $(OBJS) | $(BINDIR)
	$(CC) $(CFLAGS) -o $@ $(OBJS)

# Compilação dos .o dentro de obj/
$(OBJDIR)/%.o: %.c | $(OBJDIR)
	$(CC) $(CFLAGS) -c $< -o $@

# Criação das pastas
$(OBJDIR):
	mkdir -p $(OBJDIR)

$(BINDIR):
	mkdir -p $(BINDIR)

# Executa o programa com redirecionamento de entrada e saída
run: build
	./$(BINDIR)/$(TARGET) < entrada.txt | LC_ALL=C sort -n > saida.txt

# Remove binários e temporários
clean:
	rm -rf $(OBJDIR) $(BINDIR) *~ core
