################################################################################
# Automatically-generated file. Do not edit!
# Toolchain: GNU Tools for STM32 (14.3.rel1)
################################################################################

# Add inputs and outputs from these tool invocations to the build variables 
C_SRCS += \
../Drivers/User_Drivers/Src/CAN_Driver.c \
../Drivers/User_Drivers/Src/UART_Driver.c 

OBJS += \
./Drivers/User_Drivers/Src/CAN_Driver.o \
./Drivers/User_Drivers/Src/UART_Driver.o 

C_DEPS += \
./Drivers/User_Drivers/Src/CAN_Driver.d \
./Drivers/User_Drivers/Src/UART_Driver.d 


# Each subdirectory must supply rules for building sources it contributes
Drivers/User_Drivers/Src/%.o Drivers/User_Drivers/Src/%.su Drivers/User_Drivers/Src/%.cyclo: ../Drivers/User_Drivers/Src/%.c Drivers/User_Drivers/Src/subdir.mk
	arm-none-eabi-gcc "$<" -mcpu=cortex-m4 -std=gnu11 -g3 -DDEBUG -DUSE_HAL_DRIVER -DSTM32F407xx -c -I../Core/Inc -I../Drivers/STM32F4xx_HAL_Driver/Inc -I../Drivers/STM32F4xx_HAL_Driver/Inc/Legacy -I../Drivers/CMSIS/Device/ST/STM32F4xx/Include -I../Drivers/CMSIS/Include -I"C:/Users/mertk/Desktop/BMT/BMT_Hidrocar_AKS_STM32F407VGT6/Drivers/User_Drivers/Inc" -O0 -ffunction-sections -fdata-sections -Wall -fstack-usage -fcyclomatic-complexity -MMD -MP -MF"$(@:%.o=%.d)" -MT"$@" --specs=nano.specs -mfpu=fpv4-sp-d16 -mfloat-abi=hard -mthumb -o "$@"

clean: clean-Drivers-2f-User_Drivers-2f-Src

clean-Drivers-2f-User_Drivers-2f-Src:
	-$(RM) ./Drivers/User_Drivers/Src/CAN_Driver.cyclo ./Drivers/User_Drivers/Src/CAN_Driver.d ./Drivers/User_Drivers/Src/CAN_Driver.o ./Drivers/User_Drivers/Src/CAN_Driver.su ./Drivers/User_Drivers/Src/UART_Driver.cyclo ./Drivers/User_Drivers/Src/UART_Driver.d ./Drivers/User_Drivers/Src/UART_Driver.o ./Drivers/User_Drivers/Src/UART_Driver.su

.PHONY: clean-Drivers-2f-User_Drivers-2f-Src

