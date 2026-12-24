# Sakarya Üniversitesi - Bilgisayar Mühendisliği Bölümü
# 2026-2027 Güz İşletim Sistemleri Dersi Projesi (Grup 55)
# Çoklu İş Parçacıklı Üretici-Tüketici Sistemi Makefile

CC       := gcc
CFLAGS   := -std=c11 -Wall -Wextra -O2 -pthread -Isrc
LDFLAGS  := -pthread
TARGET   := proje
BUILD_DIR := build

# src/ ve src/common/ altındaki tüm .c dosyalarını otomatik keşfeder
SRCS := $(wildcard src/*.c) $(wildcard src/common/*.c)
OBJS := $(patsubst src/%.c,$(BUILD_DIR)/%.o,$(SRCS))

# Linux/WSL ve Windows (MinGW) ortamları için taşınabilir dizin/silme komutları
ifeq ($(OS),Windows_NT)
    EXE_EXT := .exe
    MKDIR_BUILD = cmd /C "if not exist $(BUILD_DIR)\common mkdir $(BUILD_DIR)\common"
    CLEAN_CMD   = cmd /C "if exist $(BUILD_DIR) rmdir /S /Q $(BUILD_DIR) & if exist $(TARGET).exe del /F /Q $(TARGET).exe & if exist $(TARGET) del /F /Q $(TARGET)"
else
    EXE_EXT :=
    MKDIR_BUILD = mkdir -p $(BUILD_DIR)/common
    CLEAN_CMD   = rm -rf $(BUILD_DIR) $(TARGET) $(TARGET).exe
endif

.PHONY: all clean run help

all: $(TARGET)$(EXE_EXT)

$(TARGET)$(EXE_EXT): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $(OBJS) $(LDFLAGS)

$(BUILD_DIR)/%.o: src/%.c
	@$(MKDIR_BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

run: all
	./$(TARGET)$(EXE_EXT) configs/deney1_dusuk_yuk.txt

clean:
	$(CLEAN_CMD)

help:
	@echo "Kullanilabilir hedefler:"
	@echo "  make        : Projeyi derler ve './proje' calistirilabilir dosyasini uretir"
	@echo "  make run    : Deney 1 yapilandirmasi ile uygulamayi calistirir"
	@echo "  make clean  : Derleme ciktilarini temizler"
