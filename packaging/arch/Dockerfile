# Arch Linux build environment: Nitid compiled from source against Arch's own packages (newest libraries).
# Built and used by packaging/arch/docker-build.sh, locally and in GitHub Actions (build-arch.yml); the image
# (nitid-build:arch) is kept between builds. Sources are bind-mounted, build output lives in a Docker volume.
FROM archlinux:latest
COPY install-build-deps.sh /tmp/install-build-deps.sh
RUN bash /tmp/install-build-deps.sh && rm /tmp/install-build-deps.sh
ENV PATH=/opt/cuda/bin:$PATH CUDA_PATH=/opt/cuda
WORKDIR /src
