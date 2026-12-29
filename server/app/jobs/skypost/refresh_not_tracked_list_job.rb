class Skypost::RefreshNotTrackedListJob < ApplicationJob
  CACHE_KEY = "skypost/not_tracked_list/refresh_enqueued".freeze
  ENQUEUE_COOLDOWN = 5.minutes

  queue_as :default
  limits_concurrency to: 1, key: "skypost-refresh-not-tracked-list"
  retry_on Net::OpenTimeout, Net::ReadTimeout, SocketError, Skypost::NotTrackedList::Unavailable,
           wait: 5.minutes, attempts: 3

  def self.enqueue_if_needed
    if Rails.cache.write(CACHE_KEY, true, unless_exist: true, expires_in: ENQUEUE_COOLDOWN)
      perform_later
    end
  end

  def perform
    Skypost::NotTrackedList.refresh
  end
end
