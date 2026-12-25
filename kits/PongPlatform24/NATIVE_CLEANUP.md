# 原生目标清理与保留依赖

当前主目标为iOS18.6.2/22G100/arm64e，旧18.7.10 arm64目标保留在Git历史，不再作为当前可选系统或Actions镜像产物。

删除了旧arm64预链接／peripheral启动入口、旧IPSW下载／组件入口、整窗OS复制入口、旧OS profile、arm64主/CI defconfig、22H374专用GPU配置、旧目标补丁目录、旧用户态副本及历史arm64运行记录。旧托管镜像打包job只适用于旧ABI，已由原生源码依赖检查替换；原生镜像须提供匹配私有ABI/固件后本机构建。

原生series仍依赖的12项Darwin24补丁已原样迁入根目录`patches/xnu-ios18e`，内容不因清理而改变。完整根目录`userland/`、Pong驱动、原生PAC/父类绑定、SIM/IPA/WAN/PDP以及当前Generic CoreMedia/FileProvider修补均保留。驱动submodule指针不因清理而重置。

以下历史名称继续保留，因为原生构建实际调用它们：

| 共享入口 | 原生用途 |
| --- | --- |
| `build-ipados18-pong-macos.py` | 准备所选XNU/Apple公开源，原生入口明确传入22G100 defconfig/patch-dir |
| `build-xnu-ipados18.sh` | 生成原生arm64e编译配方的公共模板，native wrapper替换架构/父类ABI与驱动输入 |
| `build-ipados18-bootimg-local.py` | 最终Android/Fastboot容器封装 |
| `userland/build-ipados18.py` | 原生init、UI、音频、容器及launchd工具；发行版本由原生配置选择 |
| `refer/ipados18`缓存路径 | 既有Apple公开源缓存路径，可继续复用，不表示选择旧用户态ABI |

未按名称批量删除这些文件，也未引入旧系统的Apple二进制。原生辅助模块默认且只接受22G100/arm64e，避免未配置时退回旧版本。

旧记录中的相对链接迁移到不可变Git历史链接。根README、board、OS profile、kit入口、Actions和porting记录均改为原生目标。依赖清单检查会逐项确认原生patch、脚本和源文件存在，再生成实际独立源目录。

系统更新采用REC按需读取及修改块提交，不再整窗复制/备份OS。用户数据、固件、原始恢复输入和当前所需构建依赖不属于遗留清理范围。

清理后独立源码已完成完整arm64e内核重编译（returncode0），UI库及静态init编译通过；原生补丁引用和主文档链接均进行依赖检查。

更新入口采用macOS原生`fs_usage`磁盘写请求确定实际修改范围，使用原生APFS的4096-byte块大小。完整记录从挂载前持续至卸载后，失败/超时/丢失事件时拒绝提交。读取最终改动内容仍通过原生DiskImages驱动；不解析shadow内部位图或映射。容器检查点/header最后提交。

实机按该路径提交471040bytes，当前OS可正常解析，基带固件命名空间已进入当前文件系统；无需完整系统副本。最早位图推导错误曾遗漏修改，原入口已停用，后续只使用原生写请求路径。
