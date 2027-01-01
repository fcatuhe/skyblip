require "test_helper"
require_relative "../../test_helpers/release_entries"

class Briefing::FirmwaresControllerTest < ActionDispatch::IntegrationTest
  include ReleaseEntries

  test "the firmware page renders the file picker and a separate shelf request without GitHub" do
    get "/briefing/devices/go-00012a/firmware"

    assert_response :success
    assert_select "input[type=file]"
    assert_select "turbo-frame#firmware_shelf[src='/briefing/firmwares']"
  end

  test "the recovery steps follow the device's product" do
    get "/briefing/devices/go-00012a/firmware"
    assert_select ".firmware-recovery .note", text: /RESET twice.*TECHOBOOT/

    get "/briefing/devices/bravo-3f2a/firmware"
    assert_select ".firmware-recovery .note", text: /hold its button.*named X1/
    assert_select ".firmware-recovery .note", text: /TECHOBOOT|RESET/, count: 0
  end

  test "the firmware page ends on a quiet row to the channel page" do
    get "/briefing/devices/go-00012a/firmware"

    assert_select ".unit-rows a.unit-row[hidden][href='/briefing/devices/go-00012a/firmware/channel']", text: /Channel/
    assert_select ".unit-row .chip[data-firmware-target=channelValue]"
    assert_select "a[data-firmware-target=cable][hidden][href='/briefing/setup?channel=development']", text: "Install by USB cable"
    assert_select "a[data-firmware-target=cableRelease][hidden][href='/briefing/setup']"
  end

  test "the shelf is populated from published releases on its own request" do
    VCR.use_cassette("github/releases") do
      get "/briefing/firmwares"
    end

    assert_response :success
    assert_select "turbo-frame#firmware_shelf select[data-shelf]"
    assert_select "select[data-shelf][data-betas='']"
    assert_select "option[data-track=development][data-key='212602F2'][data-build]", minimum: 1
    assert_select "option[data-track=development][data-branch]", minimum: 1
    assert_select "option[value*='/dev-1765/'][data-version='0.1.0+1765']", count: 3
    assert_select "option[value^='/releases/dev-']", minimum: 1
    assert_select "option[data-product=go][value*='/skyblip-go-']", minimum: 1
    assert_select "option[data-product=bravo][value*='/skyblip-bravo-']", minimum: 1
    images = css_select("option[data-kind]")
    assert_equal %w[base] * 8 + %w[full] * 4, images.map { |option| option["data-kind"] }
    assert_equal "/releases/dev-1765/skyblip-bravo-dev-1765.signed.bin", images.first["value"]
    assert_equal "/releases/dev-1765/skyblip-go-dev-1765.full.signed.bin", images[8]["value"]
    assert_equal [ "skyBlip dev 0.1.0+1765", "skyBlip dev 0.1.0+1765, with the motion sensor firmware" ], [ images.first.text, images[8].text ]
  end

  test "the shelf carries each main build's technical changes, newest first, for the page to pick from" do
    VCR.use_cassette("github/releases") do
      get "/briefing/firmwares"
    end

    sections = css_select("template[data-changes] section[data-track=development]")
    assert_equal %w[0.1.0+1765 0.1.0+1758 0.1.0+1748], sections.map { |section| section["data-version"] }
    assert_equal [ nil, nil, nil ], sections.map { |section| section["data-group"] }
    assert_select sections.first, "li a[href='https://github.com/fcatuhe/skyblip/pull/351']", text: "infra(deps): track emsdk, doctest and Zephyr with Dependabot"
  end

  test "the shelf separates skyBlip and skyPost release notes by data-group" do
    body = "## What's new\n\n### skyBlip\n\n- USB cable link.\n\n### skyPost\n\n- METAR QNH page.\n"
    entries = [ release_entry("v0.8.6", build: "0.8.6+4320", body:, assets: %w[skyblip-go-0.8.6.signed.bin skypost-0.8.6.signed.bin]) ]
    stub_request(:get, Release::API_URL).to_return(status: 200, body: entries.to_json)

    get "/briefing/firmwares"

    assert_response :success
    assert_select "template[data-changes] section[data-version='0.8.6'][data-group='skyblip'] li", text: "USB cable link."
    assert_select "template[data-changes] section[data-version='0.8.6'][data-group='skypost'] li", text: "METAR QNH page."
  end

  test "a GitHub failure leaves an explicit message instead of an empty shelf" do
    VCR.use_cassette("github/unavailable") do
      get "/briefing/firmwares"
    end

    assert_response :success
    assert_select "turbo-frame#firmware_shelf [role=status]", text: /unavailable/
    assert_select "select", count: 0
  end
end
