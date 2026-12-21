class Fslite < Formula
  desc "Embedded file engine with a C ABI, SQLite-backed volume format"
  homepage "https://github.com/webong/FSLite"
  license "MIT"

  if OS.mac? && Hardware::CPU.arm?
    url "https://github.com/webong/FSLite/releases/download/v#{version}/fslite-#{version}-aarch64-macos.tar.gz"
    sha256 "{{AARCH64_MACOS_SHA256}}"
  elsif OS.mac?
    url "https://github.com/webong/FSLite/releases/download/v#{version}/fslite-#{version}-x86_64-macos.tar.gz"
    sha256 "{{X86_64_MACOS_SHA256}}"
  elsif OS.linux? && Hardware::CPU.arm?
    url "https://github.com/webong/FSLite/releases/download/v#{version}/fslite-#{version}-aarch64-linux-gnu.tar.gz"
    sha256 "{{AARCH64_LINUX_SHA256}}"
  else
    url "https://github.com/webong/FSLite/releases/download/v#{version}/fslite-#{version}-x86_64-linux-gnu.tar.gz"
    sha256 "{{X86_64_LINUX_SHA256}}"
  end

  version "0.2.0"

  def install
    lib.install Dir["lib/*"]
    include.install Dir["include/*"]
    bin.install Dir["bin/*"]
  end

  test do
    system "#{bin}/fslite", "version"
  end
end
