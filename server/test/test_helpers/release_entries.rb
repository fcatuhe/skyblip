module ReleaseEntries
  private
    def release_entry(tag, build: nil, at: "2026-12-25T00:00:00Z", prerelease: !tag.match?(/\Av[\d.]+\z/), body: "", assets: [])
      { "tag_name" => tag, "name" => [ "skyBlip", ("dev" if tag.start_with?("dev-")), build ].compact.join(" "), "prerelease" => prerelease, "draft" => false,
        "created_at" => at, "body" => body, "assets" => assets.map { it.is_a?(Hash) ? it : release_asset(it) } }
    end

    def release_asset(name, size: 500_000, sha256: Digest::SHA256.hexdigest(name))
      { "name" => name, "size" => size, "digest" => "sha256:#{sha256}" }
    end
end
