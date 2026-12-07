apt update && apt install -y curl
curl -fsSL https://opencode.ai/v2/install | bash

apt install nano
apt install sollya
apt install clang
apt install cmake
apt install libsollya-dev

export PATH="$HOME/.opencode/bin:$PATH"
echo 'export PATH="$HOME/.opencode/bin:$PATH"' >> ~/.bashrc
