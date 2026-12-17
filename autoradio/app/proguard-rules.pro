# Filament : classes appelées depuis le code natif
-keep class com.hoho.android.usbserial.** { *; }
-keepclasseswithmembernames class * { native <methods>; }
