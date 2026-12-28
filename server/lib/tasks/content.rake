namespace :content do
  namespace :sitemap do
    desc "Generate the content sitemap, compressed copy, and robots.txt"
    task generate: :environment do
      sitemap = Content::Sitemap.new(generate_robots: true)
      puts "Generated public/sitemap.xml with #{sitemap.generate} content URLs"
    end

    desc "Check that the content sitemap and robots.txt are current"
    task check: :environment do
      sitemap = Content::Sitemap.new(generate_robots: true)
      abort "Content sitemap is out of date. Run bin/rails content:sitemap:generate." unless sitemap.current?

      puts "Content sitemap and robots.txt are current"
    end
  end

  namespace :indexnow do
    desc "Check that the public IndexNow verification key file matches configuration"
    task check: :environment do
      index_now = Content::IndexNow.new
      abort "IndexNow key file is out of date: expected #{index_now.key_file_path}" unless index_now.key_file_current?

      puts "IndexNow key file #{index_now.key_file_path.basename} is current"
    end

    desc "Submit changed or published sitemap URLs to IndexNow"
    task notify: :environment do
      index_now = Content::IndexNow.new
      urls = index_now.urls_for_deploy(previous_ref: ENV["PREVIOUS_REF"])
      if urls.empty?
        puts "IndexNow: no sitemap URL changes to submit"
      else
        count = index_now.submit(urls)
        puts "IndexNow: submitted #{count} URLs"
      end
    end
  end

  namespace :share_images do
    desc "Render the 1200x630 link preview cards into content_images/share, in Chrome"
    task generate: :environment do
      ShareImages.new.generate.each { |path| puts path.relative_path_from(Rails.root) }
    end
  end

  namespace :adsl_declaration do
    desc "Print the ADS-L declaration of conformity for skyBlip Go to PDF, in Chrome"
    task generate: :environment do
      puts AdslDeclaration.new.generate.relative_path_from(Rails.root)
    end
  end
end
