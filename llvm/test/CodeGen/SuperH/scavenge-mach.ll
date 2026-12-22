; RUN: llc -O0 -mtriple=sh5eb-unknown-elf -mcpu=sh5 < %s | FileCheck %s

; At -O0, main has many spill slots and a 64-byte outgoing argument area.
; The emergency spill slot of the register scavenger is above that area,
; out of reach of mov.l @(disp,r15). The scavenger keeps the register in
; MACH instead.
; CHECK-LABEL: main:
; CHECK: lds [[R:r[0-9]+]],mach
; CHECK: sts mach,[[R]]

@g = global [4 x i32] [i32 11, i32 22, i32 33, i32 44], align 4
define i32 @main() #0 {
entry:
  %retval = alloca i32, align 4
  %s = alloca i32, align 4
  store i32 0, ptr %retval, align 4
  store i32 0, ptr %s, align 4
  %call = call double @f50(float noundef 1.452100e+02, float noundef -4.168600e+02, ptr noundef getelementptr inbounds nuw (i8, ptr @g, i32 8), double noundef 8.615240e+02, i32 noundef 33952, ptr noundef getelementptr inbounds nuw (i8, ptr @g, i32 4), i8 noundef signext -125, float noundef 7.080000e+00, float noundef -1.308600e+02)
  %mul = fmul double %call, 6.400000e+01
  %conv = fptosi double %mul to i32
  call void @puthex(i32 noundef %conv)
  %0 = load i32, ptr %s, align 4
  %mul1 = mul i32 %0, 31
  %call2 = call double @f50(float noundef 1.452100e+02, float noundef -4.168600e+02, ptr noundef getelementptr inbounds nuw (i8, ptr @g, i32 8), double noundef 8.615240e+02, i32 noundef 33952, ptr noundef getelementptr inbounds nuw (i8, ptr @g, i32 4), i8 noundef signext -125, float noundef 7.080000e+00, float noundef -1.308600e+02)
  %mul3 = fmul double %call2, 6.400000e+01
  %conv4 = fptosi double %mul3 to i32
  %add = add i32 %mul1, %conv4
  store i32 %add, ptr %s, align 4
  %call5 = call i32 @f65(i32 noundef -43309, i32 noundef -47578, i32 noundef 63948, double noundef f0xC0B43F770A3D70A4, i32 noundef 11944, i8 noundef zeroext -128, i32 noundef -85261, i32 noundef 39803, i32 noundef 3573, i16 noundef signext 2032, i32 noundef 51604, i32 noundef -24466)
  call void @puthex(i32 noundef %call5)
  %1 = load i32, ptr %s, align 4
  %mul6 = mul i32 %1, 31
  %call7 = call i32 @f65(i32 noundef -43309, i32 noundef -47578, i32 noundef 63948, double noundef f0xC0B43F770A3D70A4, i32 noundef 11944, i8 noundef zeroext -128, i32 noundef -85261, i32 noundef 39803, i32 noundef 3573, i16 noundef signext 2032, i32 noundef 51604, i32 noundef -24466)
  %add8 = add i32 %mul6, %call7
  store i32 %add8, ptr %s, align 4
  %call9 = call signext i8 @f81(i16 noundef signext -26293, double noundef f0x40B53209BA5E353F, float noundef -3.746500e+02, double noundef f0xC09EE95604189375, float noundef 2.215600e+02, i32 noundef 94995, i32 noundef 62523, i32 noundef -20376, double noundef f0x409816DB22D0E560, i32 noundef -96259, i32 noundef -49716, ptr noundef getelementptr inbounds nuw (i8, ptr @g, i32 12), i32 noundef 84046, double noundef f0x40C0C0D49BA5E354, i32 noundef -96018, i8 noundef zeroext 111)
  %conv10 = sext i8 %call9 to i32
  call void @puthex(i32 noundef %conv10)
  %2 = load i32, ptr %s, align 4
  %mul11 = mul i32 %2, 31
  %call12 = call signext i8 @f81(i16 noundef signext -26293, double noundef f0x40B53209BA5E353F, float noundef -3.746500e+02, double noundef f0xC09EE95604189375, float noundef 2.215600e+02, i32 noundef 94995, i32 noundef 62523, i32 noundef -20376, double noundef f0x409816DB22D0E560, i32 noundef -96259, i32 noundef -49716, ptr noundef getelementptr inbounds nuw (i8, ptr @g, i32 12), i32 noundef 84046, double noundef f0x40C0C0D49BA5E354, i32 noundef -96018, i8 noundef zeroext 111)
  %conv13 = sext i8 %call12 to i32
  %add14 = add i32 %mul11, %conv13
  store i32 %add14, ptr %s, align 4
  %call15 = call zeroext i8 @f98(i32 noundef -3376, double noundef f0xC0A74AE0C49BA5E3, double noundef 2.409900e+03, i32 noundef 8318, i8 noundef zeroext 10, i32 noundef -38651, i32 noundef 82444, i8 noundef zeroext -74, double noundef f0x40BDD83CED916873, double noundef f0x40ABCAC189374BC7, i8 noundef zeroext -75, i8 noundef signext 19, i8 noundef signext -47, float noundef -2.674600e+02, ptr noundef getelementptr inbounds nuw (i8, ptr @g, i32 8))
  %conv16 = zext i8 %call15 to i32
  call void @puthex(i32 noundef %conv16)
  %3 = load i32, ptr %s, align 4
  %mul17 = mul i32 %3, 31
  %call18 = call zeroext i8 @f98(i32 noundef -3376, double noundef f0xC0A74AE0C49BA5E3, double noundef 2.409900e+03, i32 noundef 8318, i8 noundef zeroext 10, i32 noundef -38651, i32 noundef 82444, i8 noundef zeroext -74, double noundef f0x40BDD83CED916873, double noundef f0x40ABCAC189374BC7, i8 noundef zeroext -75, i8 noundef signext 19, i8 noundef signext -47, float noundef -2.674600e+02, ptr noundef getelementptr inbounds nuw (i8, ptr @g, i32 8))
  %conv19 = zext i8 %call18 to i32
  %add20 = add i32 %mul17, %conv19
  store i32 %add20, ptr %s, align 4
  %call21 = call float @f113(i32 noundef -82100, ptr noundef getelementptr inbounds nuw (i8, ptr @g, i32 4), i8 noundef zeroext 120, i8 noundef zeroext -78, float noundef -2.169700e+02, double noundef f0xC08B8CBE76C8B439, ptr noundef getelementptr inbounds nuw (i8, ptr @g, i32 8))
  %mul22 = fmul float %call21, 1.600000e+01
  %conv23 = fptosi float %mul22 to i32
  call void @puthex(i32 noundef %conv23)
  %4 = load i32, ptr %s, align 4
  %mul24 = mul i32 %4, 31
  %call25 = call float @f113(i32 noundef -82100, ptr noundef getelementptr inbounds nuw (i8, ptr @g, i32 4), i8 noundef zeroext 120, i8 noundef zeroext -78, float noundef -2.169700e+02, double noundef f0xC08B8CBE76C8B439, ptr noundef getelementptr inbounds nuw (i8, ptr @g, i32 8))
  %mul26 = fmul float %call25, 1.600000e+01
  %conv27 = fptosi float %mul26 to i32
  %add28 = add i32 %mul24, %conv27
  store i32 %add28, ptr %s, align 4
  %call29 = call i32 @f115(i32 noundef -72696, i16 noundef signext 9677, i16 noundef signext -5615, i8 noundef zeroext -61, double noundef f0x40B1F4CC8B439581, float noundef -2.731300e+02, i32 noundef -87928, i8 noundef zeroext 45, i8 noundef signext -94, i32 noundef 47074, i32 noundef 89100)
  call void @puthex(i32 noundef %call29)
  %5 = load i32, ptr %s, align 4
  %mul30 = mul i32 %5, 31
  %call31 = call i32 @f115(i32 noundef -72696, i16 noundef signext 9677, i16 noundef signext -5615, i8 noundef zeroext -61, double noundef f0x40B1F4CC8B439581, float noundef -2.731300e+02, i32 noundef -87928, i8 noundef zeroext 45, i8 noundef signext -94, i32 noundef 47074, i32 noundef 89100)
  %add32 = add i32 %mul30, %call31
  store i32 %add32, ptr %s, align 4
  %call33 = call zeroext i8 @f119(i8 noundef zeroext 13, double noundef f0x40B6471CAC083127)
  %conv34 = zext i8 %call33 to i32
  call void @puthex(i32 noundef %conv34)
  %6 = load i32, ptr %s, align 4
  %mul35 = mul i32 %6, 31
  %call36 = call zeroext i8 @f119(i8 noundef zeroext 13, double noundef f0x40B6471CAC083127)
  %conv37 = zext i8 %call36 to i32
  %add38 = add i32 %mul35, %conv37
  store i32 %add38, ptr %s, align 4
  ret i32 0
}
declare void @puthex(i32 noundef)
declare double @f50(float noundef, float noundef, ptr noundef, double noundef, i32 noundef, ptr noundef, i8 noundef signext, float noundef, float noundef)
declare i32 @f65(i32 noundef, i32 noundef, i32 noundef, double noundef, i32 noundef, i8 noundef zeroext, i32 noundef, i32 noundef, i32 noundef, i16 noundef signext, i32 noundef, i32 noundef)
declare signext i8 @f81(i16 noundef signext, double noundef, float noundef, double noundef, float noundef, i32 noundef, i32 noundef, i32 noundef, double noundef, i32 noundef, i32 noundef, ptr noundef, i32 noundef, double noundef, i32 noundef, i8 noundef zeroext)
declare zeroext i8 @f98(i32 noundef, double noundef, double noundef, i32 noundef, i8 noundef zeroext, i32 noundef, i32 noundef, i8 noundef zeroext, double noundef, double noundef, i8 noundef zeroext, i8 noundef signext, i8 noundef signext, float noundef, ptr noundef)
declare float @f113(i32 noundef, ptr noundef, i8 noundef zeroext, i8 noundef zeroext, float noundef, double noundef, ptr noundef)
declare i32 @f115(i32 noundef, i16 noundef signext, i16 noundef signext, i8 noundef zeroext, double noundef, float noundef, i32 noundef, i8 noundef zeroext, i8 noundef signext, i32 noundef, i32 noundef)
declare zeroext i8 @f119(i8 noundef zeroext, double noundef)

attributes #0 = { noinline nounwind optnone "frame-pointer"="all" }
