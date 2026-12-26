cmake_minimum_required(VERSION 3.15)
project(DestinX LANGUAGES C ASM_NASM)

file(GLOB_RECURSE KERNEL_SOURCES CONFIGURE_DEPENDS "*.c" "*.asm")
list(FILTER KERNEL_SOURCES EXCLUDE REGEX "files/.*")
list(FILTER KERNEL_SOURCES EXCLUDE REGEX "build.*/.*")

add_executable(kernel.bin ${KERNEL_SOURCES})

target_compile_features(kernel.bin PRIVATE c_std_99)
target_include_directories(kernel.bin PRIVATE include)

if(CMAKE_SYSTEM_PROCESSOR STREQUAL "x86_64")
    target_compile_options(kernel.bin PRIVATE 
        $<$<COMPILE_LANGUAGE:C>:
            ${X86_64_KERNEL_C_FLAGS}
            $<$<CONFIG:Debug>:-Og -g3>
            $<$<NOT:$<CONFIG:Debug>>:-O2 -g>
        >
        $<$<COMPILE_LANGUAGE:ASM_NASM>:${X86_64_KERNEL_ASM_FLAGS}>
    )
endif()

target_link_options(kernel.bin PRIVATE 
    "-T${CMAKE_CURRENT_SOURCE_DIR}/arch/x86_64/boot/linker.ld"
    "-ffreestanding"
    "$<$<CONFIG:Debug>:-Og>"
    "$<$<NOT:$<CONFIG:Debug>>:-O2>"
    "-nostdlib"
)

target_link_libraries(kernel.bin PRIVATE gcc)

add_custom_command(
    TARGET kernel.bin
    POST_BUILD
    COMMAND x86_64-elf-objcopy --only-keep-debug $<TARGET_FILE:kernel.bin> "${CMAKE_CURRENT_BINARY_DIR}/kernel.sym"
    COMMAND x86_64-elf-strip --strip-debug $<TARGET_FILE:kernel.bin>
    COMMAND grub-file --is-x86-multiboot2 $<TARGET_FILE:kernel.bin>
    COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:kernel.bin> "${CMAKE_CURRENT_SOURCE_DIR}/isodir/boot/kernel.bin"
    COMMAND grub-mkrescue -o kernel.iso "${CMAKE_CURRENT_SOURCE_DIR}/isodir"
)

add_custom_command(
    OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/test.bin" "${CMAKE_CURRENT_BINARY_DIR}/test.elf"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/files/test.asm"
    COMMAND nasm -f bin "${CMAKE_CURRENT_SOURCE_DIR}/files/test.asm" -o "${CMAKE_CURRENT_BINARY_DIR}/test.bin"
    COMMAND nasm -f elf64 "${CMAKE_CURRENT_SOURCE_DIR}/files/test.asm" -o "${CMAKE_CURRENT_BINARY_DIR}/test_user.o"
    COMMAND x86_64-elf-ld "${CMAKE_CURRENT_BINARY_DIR}/test_user.o" -o "${CMAKE_CURRENT_BINARY_DIR}/test.elf"
    COMMAND ${CMAKE_COMMAND} -E remove "${CMAKE_CURRENT_BINARY_DIR}/test_user.o"
)

add_custom_command(
    OUTPUT "${CMAKE_BINARY_DIR}/disk.img"
    DEPENDS 
        "${CMAKE_CURRENT_SOURCE_DIR}/files/test.txt"
        "${CMAKE_CURRENT_BINARY_DIR}/test.bin"
        "${CMAKE_CURRENT_BINARY_DIR}/test.elf"
    COMMAND mkfs.dfs disk.img 32
    COMMAND dfs-tools disk.img mkdir /usr
    COMMAND dfs-tools disk.img mkdir /usr/bin
    COMMAND dfs-tools disk.img mkdir /usr/txt
    COMMAND dfs-tools disk.img add "${CMAKE_CURRENT_SOURCE_DIR}/files/test.txt" /usr/txt/test.txt
    COMMAND dfs-tools disk.img add "${CMAKE_CURRENT_BINARY_DIR}/test.bin" /usr/bin/test.bin
    COMMAND dfs-tools disk.img add "${CMAKE_CURRENT_BINARY_DIR}/test.elf" /usr/bin/test.elf
)

add_custom_target(dfs_disk ALL DEPENDS "${CMAKE_BINARY_DIR}/disk.img")

if(${CMAKE_SYSTEM_PROCESSOR} STREQUAL "x86_64")
    set(QEMU_ARCH_BINARY "qemu-system-x86_64")
elseif(${CMAKE_SYSTEM_PROCESSOR} STREQUAL "i686" OR ${CMAKE_SYSTEM_PROCESSOR} STREQUAL "i386")
    set(QEMU_ARCH_BINARY "qemu-system-i386")
else()
    set(QEMU_ARCH_BINARY "qemu-system-${CMAKE_SYSTEM_PROCESSOR}")
endif()

set(QEMU_BASE_FLAGS 
    -m 4096 
    -machine q35,acpi=on,smm=off
    -serial stdio 
    -display gtk,zoom-to-fit=off
    -drive id=disk,file=disk.img,format=raw,if=none,snapshot=on
    -device ide-hd,drive=disk,bus=ide.0 
    -device virtio-gpu-pci,disable-legacy=on
)

add_custom_target(run
    COMMAND ${QEMU_ARCH_BINARY} -cdrom kernel.iso ${QEMU_BASE_FLAGS} -accel kvm -cpu host,migratable=no,+invtsc
    DEPENDS kernel.bin dfs_disk
    USES_TERMINAL
)

add_custom_target(debug
    COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_SOURCE_DIR}/logs
    COMMAND ${QEMU_ARCH_BINARY} -cdrom kernel.iso ${QEMU_BASE_FLAGS} -cpu max,+invtsc -no-reboot -no-shutdown -d int,cpu_reset -D ${CMAKE_SOURCE_DIR}/logs/qemu.log -s -S
    DEPENDS kernel.bin dfs_disk
    USES_TERMINAL
)