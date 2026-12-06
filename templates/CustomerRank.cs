using Abp.Domain.Entities.Auditing;
using System;
using System.Collections.Generic;
using System.ComponentModel.DataAnnotations;
using System.Linq;
using System.Text;
using System.Threading.Tasks;

namespace RhyolitePos.Models
{
    public class CustomerRank : FullAuditedEntity<Guid>, Abp.Domain.Entities.IMustHaveTenant
    {
        [MaxLength(35)]
        public string Name { get; set; }
        public decimal MinimumOrderLimit { get; set; }
        public decimal InStoreDiscount { get; set; }
        public decimal OnlineDiscount { get; set; }
        public int TenantId { get; set; }
    }
}
