; SPDX-License-Identifier: MIT
; Completed full-workspace GPU presentation to the immutable Pong panel.
; Pixel-center bilinear filtering in SDR code space; identical dimensions
; preserve the original half-code conversion and opaque BGRA values exactly.
; Params: output width/height, source/destination word pitch, source width/
; height, source format (1 BGRA8, 2 linear half, 3 encoded half), reserved.
target datalayout = "e-p:64:64:64-i1:8:8-i8:8:8-i16:16:16-i32:32:32-i64:64:64-f32:32:32-f64:64:64-v16:16:16-v24:32:32-v32:32:32-v48:64:64-v64:64:64-v96:128:128-v128:128:128-v192:256:256-v256:256:256-v512:512:512-v1024:1024:1024-n8:16:32"
target triple = "air64_v28-apple-macosx26.0.0"

define internal i32 @pixel(ptr addrspace(1) %src, ptr addrspace(1) %table, i32 %stride, i32 %x, i32 %y, i32 %format) alwaysinline nounwind {
entry:
  %wide = icmp ne i32 %format, 1
  %step = select i1 %wide, i32 2, i32 1
  %y64 = zext i32 %y to i64
  %stride64 = zext i32 %stride to i64
  %x64 = zext i32 %x to i64
  %step64 = zext i32 %step to i64
  %row = mul i64 %y64, %stride64
  %column = mul i64 %x64, %step64
  %index64 = add i64 %row, %column
  %p = getelementptr inbounds i32, ptr addrspace(1) %src, i64 %index64
  %lo = load i32, ptr addrspace(1) %p, align 4
  br i1 %wide, label %half, label %bgra
bgra:
  %opaque = or i32 %lo, -16777216
  ret i32 %opaque
half:
  %p1 = getelementptr inbounds i32, ptr addrspace(1) %p, i64 1
  %hi = load i32, ptr addrspace(1) %p1, align 4
  %r = and i32 %lo, 65535
  %g = lshr i32 %lo, 16
  %b = and i32 %hi, 65535
  %r64 = zext i32 %r to i64
  %g64 = zext i32 %g to i64
  %b64 = zext i32 %b to i64
  %rp = getelementptr inbounds i32, ptr addrspace(1) %table, i64 %r64
  %gp = getelementptr inbounds i32, ptr addrspace(1) %table, i64 %g64
  %bp = getelementptr inbounds i32, ptr addrspace(1) %table, i64 %b64
  %rv = load i32, ptr addrspace(1) %rp, align 4
  %gv = load i32, ptr addrspace(1) %gp, align 4
  %bv = load i32, ptr addrspace(1) %bp, align 4
  %rs = shl i32 %rv, 16
  %gs = shl i32 %gv, 8
  %rg = or i32 %rs, %gs
  %rgb = or i32 %rg, %bv
  %rgba = or i32 %rgb, -16777216
  ret i32 %rgba
}

; Quotient/remainder keep all pixel-center arithmetic in bounded uint32:
; dimensions <=16384, so the largest numerator is below 2^30.
define internal i32 @coordinate(i32 %p, i32 %source, i32 %target) alwaysinline nounwind {
  %twice = shl i32 %p, 1
  %center = add i32 %twice, 1
  %n = mul i32 %center, %source
  %q = udiv i32 %n, %target
  %r = urem i32 %n, %target
  %whole = shl i32 %q, 7
  %fraction_n = shl i32 %r, 7
  %fraction = udiv i32 %fraction_n, %target
  %fixed = add i32 %whole, %fraction
  %positive = icmp ugt i32 %fixed, 128
  %shifted = sub i32 %fixed, 128
  %result = select i1 %positive, i32 %shifted, i32 0
  ret i32 %result
}

define internal i32 @mix(i32 %a, i32 %b, i32 %weight) alwaysinline nounwind {
  %inverse = sub i32 256, %weight
  %bas = lshr i32 %a, 0
  %bbs = lshr i32 %b, 0
  %ba = and i32 %bas, 255
  %bb = and i32 %bbs, 255
  %bav = mul i32 %ba, %inverse
  %bbv = mul i32 %bb, %weight
  %bsum = add i32 %bav, %bbv
  %bround = add i32 %bsum, 128
  %bvalue = lshr i32 %bround, 8
  %bout = shl i32 %bvalue, 0
  %gas = lshr i32 %a, 8
  %gbs = lshr i32 %b, 8
  %ga = and i32 %gas, 255
  %gb = and i32 %gbs, 255
  %gav = mul i32 %ga, %inverse
  %gbv = mul i32 %gb, %weight
  %gsum = add i32 %gav, %gbv
  %ground = add i32 %gsum, 128
  %gvalue = lshr i32 %ground, 8
  %gout = shl i32 %gvalue, 8
  %ras = lshr i32 %a, 16
  %rbs = lshr i32 %b, 16
  %ra = and i32 %ras, 255
  %rb = and i32 %rbs, 255
  %rav = mul i32 %ra, %inverse
  %rbv = mul i32 %rb, %weight
  %rsum = add i32 %rav, %rbv
  %rround = add i32 %rsum, 128
  %rvalue = lshr i32 %rround, 8
  %rout = shl i32 %rvalue, 16
  %rg = or i32 %rout, %gout
  %rgb = or i32 %rg, %bout
  %result = or i32 %rgb, -16777216
  ret i32 %result
}

define void @scanout_scale(ptr addrspace(1) noundef readonly "air-buffer-no-alias" %src, ptr addrspace(1) noundef "air-buffer-no-alias" %dst, ptr addrspace(1) noundef readonly "air-buffer-no-alias" %table, ptr addrspace(2) noundef readonly align 16 dereferenceable(32) "air-buffer-no-alias" %p, <2 x i32> noundef %gid) local_unnamed_addr #0 {
entry:
  %p0 = getelementptr inbounds i32, ptr addrspace(2) %p, i64 0
  %w = load i32, ptr addrspace(2) %p0, align 4
  %p1 = getelementptr inbounds i32, ptr addrspace(2) %p, i64 1
  %h = load i32, ptr addrspace(2) %p1, align 4
  %p2 = getelementptr inbounds i32, ptr addrspace(2) %p, i64 2
  %ss = load i32, ptr addrspace(2) %p2, align 4
  %p3 = getelementptr inbounds i32, ptr addrspace(2) %p, i64 3
  %ds = load i32, ptr addrspace(2) %p3, align 4
  %p4 = getelementptr inbounds i32, ptr addrspace(2) %p, i64 4
  %sw = load i32, ptr addrspace(2) %p4, align 4
  %p5 = getelementptr inbounds i32, ptr addrspace(2) %p, i64 5
  %sh = load i32, ptr addrspace(2) %p5, align 4
  %p6 = getelementptr inbounds i32, ptr addrspace(2) %p, i64 6
  %format = load i32, ptr addrspace(2) %p6, align 4
  %x = extractelement <2 x i32> %gid, i64 0
  %y = extractelement <2 x i32> %gid, i64 1
  %inx = icmp ult i32 %x, %w
  %iny = icmp ult i32 %y, %h
  %in = and i1 %inx, %iny
  br i1 %in, label %body, label %done
body:
  %u = call i32 @coordinate(i32 %x, i32 %sw, i32 %w)
  %v = call i32 @coordinate(i32 %y, i32 %sh, i32 %h)
  %ux = lshr i32 %u, 8
  %vy = lshr i32 %v, 8
  %wx = and i32 %u, 255
  %wy = and i32 %v, 255
  %ux1 = add i32 %ux, 1
  %vy1 = add i32 %vy, 1
  %xinside = icmp ult i32 %ux1, %sw
  %yinside = icmp ult i32 %vy1, %sh
  %x1 = select i1 %xinside, i32 %ux1, i32 %ux
  %y1 = select i1 %yinside, i32 %vy1, i32 %vy
  %a = call i32 @pixel(ptr addrspace(1) %src, ptr addrspace(1) %table, i32 %ss, i32 %ux, i32 %vy, i32 %format)
  %b = call i32 @pixel(ptr addrspace(1) %src, ptr addrspace(1) %table, i32 %ss, i32 %x1, i32 %vy, i32 %format)
  %c = call i32 @pixel(ptr addrspace(1) %src, ptr addrspace(1) %table, i32 %ss, i32 %ux, i32 %y1, i32 %format)
  %d = call i32 @pixel(ptr addrspace(1) %src, ptr addrspace(1) %table, i32 %ss, i32 %x1, i32 %y1, i32 %format)
  %top = call i32 @mix(i32 %a, i32 %b, i32 %wx)
  %bottom = call i32 @mix(i32 %c, i32 %d, i32 %wx)
  %value = call i32 @mix(i32 %top, i32 %bottom, i32 %wy)
  %y64 = zext i32 %y to i64
  %ds64 = zext i32 %ds to i64
  %x64 = zext i32 %x to i64
  %row = mul i64 %y64, %ds64
  %index64 = add i64 %row, %x64
  %output = getelementptr inbounds i32, ptr addrspace(1) %dst, i64 %index64
  store i32 %value, ptr addrspace(1) %output, align 4
  br label %done
done:
  ret void
}

attributes #0 = { mustprogress nofree norecurse nosync nounwind willreturn "frame-pointer"="all" "min-legal-vector-width"="0" "no-builtins" "no-trapping-math"="true" "stack-protector-buffer-size"="8" }

!llvm.module.flags = !{!0, !1, !2, !3, !4, !5, !6, !7, !8}
!air.kernel = !{!9}
!air.compile_options = !{!17, !18}
!llvm.ident = !{!19}
!air.version = !{!20}
!air.language_version = !{!21}

!0 = !{i32 2, !"SDK Version", [2 x i32] [i32 27, i32 0]}
!1 = !{i32 1, !"wchar_size", i32 4}
!2 = !{i32 7, !"frame-pointer", i32 2}
!3 = !{i32 7, !"air.max_device_buffers", i32 31}
!4 = !{i32 7, !"air.max_constant_buffers", i32 31}
!5 = !{i32 7, !"air.max_threadgroup_buffers", i32 31}
!6 = !{i32 7, !"air.max_textures", i32 128}
!7 = !{i32 7, !"air.max_read_write_textures", i32 8}
!8 = !{i32 7, !"air.max_samplers", i32 16}
!9 = !{ptr @scanout_scale, !10, !11}
!10 = !{}
!11 = !{!12, !13, !14, !15, !16}
!12 = !{i32 0, !"air.buffer", !"air.location_index", i32 0, i32 1, !"air.read", !"air.address_space", i32 1, !"air.arg_type_size", i32 4, !"air.arg_type_align_size", i32 4, !"air.arg_type_name", !"uint", !"air.arg_name", !"src"}
!13 = !{i32 1, !"air.buffer", !"air.location_index", i32 1, i32 1, !"air.read_write", !"air.address_space", i32 1, !"air.arg_type_size", i32 4, !"air.arg_type_align_size", i32 4, !"air.arg_type_name", !"uint", !"air.arg_name", !"dst"}
!14 = !{i32 2, !"air.buffer", !"air.location_index", i32 2, i32 1, !"air.read", !"air.address_space", i32 1, !"air.arg_type_size", i32 4, !"air.arg_type_align_size", i32 4, !"air.arg_type_name", !"uint", !"air.arg_name", !"table"}
!15 = !{i32 3, !"air.buffer", !"air.buffer_size", i32 32, !"air.location_index", i32 3, i32 1, !"air.read", !"air.address_space", i32 2, !"air.struct_type_info", !22, !"air.arg_type_size", i32 32, !"air.arg_type_align_size", i32 16, !"air.arg_type_name", !"ScanoutScaleParams", !"air.arg_name", !"p"}
!16 = !{i32 4, !"air.thread_position_in_grid", !"air.arg_type_name", !"uint2", !"air.arg_name", !"gid"}
!17 = !{!"air.compile.denorms_disable"}
!18 = !{!"air.compile.fast_math_enable"}
!19 = !{!"Apple metal version 32023.921 (metalfe-32023.921.6)"}
!20 = !{i32 2, i32 8, i32 0}
!21 = !{!"Metal", i32 4, i32 0, i32 0}
!22 = !{i32 0, i32 16, i32 0, !"uint4", !"output", i32 16, i32 16, i32 0, !"uint4", !"source"}
